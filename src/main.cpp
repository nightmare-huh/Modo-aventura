#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/LevelBrowserLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;

static constexpr char const* GIST_ID = "1eea505ee50259486067e1dca385a6e3";
static constexpr char const* KEYS[] = {"facil", "normal", "dificil"};
static constexpr char const* TITLES[] = {"FACIL", "NORMAL", "DIFICIL"};

static matjson::Value g_online;  // niveles agregados por ti
static int g_world = 0;
static int g_playing = -1;
static bool g_official = false;
static int g_reward = 10;

static std::vector<int> worldLevels(int world) {
    std::vector<int> ids;
    if (world == 0) ids = {1, 2};
    else if (world == 1) ids = {3, 4};
    else ids = {5};
    if (g_online.contains(KEYS[world])) {
        for (auto& v : g_online[KEYS[world]]) {
            ids.push_back(static_cast<int>(v.asInt().unwrapOr(0)));
        }
    }
    return ids;
}

static bool levelDone(int id) {
    return Mod::get()->getSavedValue<bool>(fmt::format("done-{}", id), false);
}

class AdventureLayer : public CCLayer {
protected:
    async::TaskHolder<web::WebResponse> m_load;
    async::TaskHolder<web::WebResponse> m_save;
    TextInput* m_input = nullptr;

    bool init() override {
        if (!CCLayer::init()) return false;
        this->setKeypadEnabled(true);
        this->sync(0, false);
        return true;
    }

    void onEnter() override {
        CCLayer::onEnter();
        this->rebuild();
    }

    void addButton(CCMenu* menu, char const* text, char const* texture,
                   CCPoint pos, SEL_MenuHandler callback, int tag) {
        auto sprite = ButtonSprite::create(text, "bigFont.fnt", texture, .8f);
        sprite->setScale(.7f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
        button->setPosition(pos);
        button->setTag(tag);
        menu->addChild(button);
    }

    void rebuild() {
        this->removeAllChildren();
        auto win = CCDirector::get()->getWinSize();
        this->addChild(CCLayerGradient::create({20, 10, 60, 255}, {0, 100, 140, 255}));

        auto title = CCLabelBMFont::create(TITLES[g_world], "goldFont.fnt");
        title->setPosition({win.width / 2, win.height - 25});
        this->addChild(title);

        int coins = Mod::get()->getSavedValue<int>("coins", 0);
        auto coinLabel = CCLabelBMFont::create(fmt::format("Monedas: {}", coins).c_str(), "bigFont.fnt");
        coinLabel->setScale(.4f);
        coinLabel->setPosition({win.width - 60, win.height - 15});
        this->addChild(coinLabel);

        auto path = CCDrawNode::create();
        this->addChild(path);
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        this->addChild(menu);

        auto ids = worldLevels(g_world);
        int total = static_cast<int>(ids.size());
        CCPoint previous;
        bool open = true;
        for (int i = 0; i < total; i++) {
            CCPoint pos = {win.width * (.18f + .16f * (i % 5)), win.height - 75.f - 45.f * (i / 5)};
            if (i > 0) path->drawSegment(previous, pos, 2.f, {1.f, 1.f, 1.f, .35f});
            previous = pos;

            bool done = levelDone(ids[i]);
            bool boss = total > 1 && i == total - 1;
            char const* texture = "GJ_button_01.png";
            if (done) texture = "GJ_button_02.png";
            else if (!open) texture = "GJ_button_04.png";
            else if (boss) texture = "GJ_button_06.png";

            auto text = boss ? std::string("JEFE") : std::to_string(i + 1);
            this->addButton(menu, text.c_str(), texture, pos, menu_selector(AdventureLayer::onNode), i);
            open = done;
        }

        this->addButton(menu, "<", "GJ_button_01.png", {win.width / 2 - 100, win.height - 25},
                        menu_selector(AdventureLayer::onWorld), -1);
        this->addButton(menu, ">", "GJ_button_01.png", {win.width / 2 + 100, win.height - 25},
                        menu_selector(AdventureLayer::onWorld), 1);
        this->addButton(menu, "Salir", "GJ_button_06.png", {40, win.height - 20},
                        menu_selector(AdventureLayer::onBack), 0);

        m_input = nullptr;
        if (!Mod::get()->getSettingValue<std::string>("token").empty()) {
            m_input = TextInput::create(120.f, "ID del nivel");
            m_input->setCommonFilter(CommonFilter::Uint);
            m_input->setPosition({win.width / 2 - 100, 30});
            this->addChild(m_input);
            this->addButton(menu, "Agregar", "GJ_button_01.png", {win.width / 2 + 25, 30},
                            menu_selector(AdventureLayer::onAdmin), 0);
            this->addButton(menu, "Quitar", "GJ_button_06.png", {win.width / 2 + 120, 30},
                            menu_selector(AdventureLayer::onAdmin), 1);
        }
    }

    static web::WebRequest request() {
        auto req = web::WebRequest();
        req.userAgent("modo-aventura");
        auto token = Mod::get()->getSettingValue<std::string>("token");
        if (!token.empty()) req.header("Authorization", "Bearer " + token);
        return req;
    }

    static void notify(char const* text) {
        Notification::create(text)->show();
    }

    // id 0 = solo cargar; si no, agregar o quitar
    void sync(int id, bool remove) {
        auto url = std::string("https://api.github.com/gists/") + GIST_ID;
        int world = g_world;
        m_load.spawn(request().get(url), [this, url, id, remove, world](web::WebResponse res) {
            auto json = res.json();
            if (!res.ok() || json.isErr()) return notify("No se pudo leer la lista");
            auto root = json.unwrap();

            std::string name, text;
            for (auto& file : root["files"]) {
                name = file["filename"].asString().unwrapOr("");
                text = file["content"].asString().unwrapOr("");
                if (name == "niveles.json") break;
            }
            if (name.empty()) return notify("El ID del Gist no es correcto");

            auto data = matjson::Value::object();
            auto parsed = matjson::parse(text);
            bool good = parsed.isOk();
            if (good) data = parsed.unwrap();
            if (!data.isObject()) {
                good = false;
                data = matjson::Value::object();
            }

            if (id == 0) {
                if (!good) return notify("Lista mal escrita: usa Agregar para repararla");
                g_online = data;
                this->rebuild();
                return;
            }

            auto list = matjson::Value::array();
            if (data.contains(KEYS[world])) {
                for (auto& v : data[KEYS[world]]) {
                    if (v.asInt().unwrapOr(0) != id) list.push(v);
                }
            }
            if (!remove) list.push(id);
            data.set(KEYS[world], list);

            auto file = matjson::makeObject({{"content", data.dump()}});
            auto files = matjson::makeObject({{name, file}});
            auto req = request();
            req.bodyJSON(matjson::makeObject({{"files", files}}));
            m_save.spawn(req.send("PATCH", url), [this, data](web::WebResponse res) {
                if (!res.ok()) return notify("No se guardo: revisa el token");
                g_online = data;
                this->rebuild();
                notify("Lista actualizada");
            });
        });
    }

    void onNode(CCObject* sender) {
        int i = sender->getTag();
        auto ids = worldLevels(g_world);
        int total = static_cast<int>(ids.size());
        if (i >= total) return;
        if (i > 0 && !levelDone(ids[i]) && !levelDone(ids[i - 1])) {
            FLAlertLayer::create("Bloqueado", "Completa el nivel anterior.", "OK")->show();
            return;
        }
        g_playing = ids[i];
        g_reward = (i > 0 && i == total - 1) ? 30 : 10;
        g_official = g_playing <= 22;

        if (g_official) {
            auto level = GameLevelManager::get()->getMainLevel(g_playing, false);
            CCDirector::get()->replaceScene(
                CCTransitionFade::create(.5f, PlayLayer::scene(level, false)));
        } else {
            auto search = GJSearchObject::create(SearchType::Search, std::to_string(g_playing));
            CCDirector::get()->pushScene(
                CCTransitionFade::create(.5f, LevelBrowserLayer::scene(search)));
        }
    }

    void onAdmin(CCObject* sender) {
        if (!m_input) return;
        int id = numFromString<int>(m_input->getString()).unwrapOr(0);
        if (id > 0) this->sync(id, sender->getTag() == 1);
    }

    void onWorld(CCObject* sender) {
        g_world = (g_world + sender->getTag() + 3) % 3;
        this->rebuild();
    }

    void onBack(CCObject*) {
        CCDirector::get()->replaceScene(
            CCTransitionFade::create(.5f, MenuLayer::scene(false)));
    }

    void keyBackClicked() override {
        this->onBack(nullptr);
    }

public:
    static AdventureLayer* create() {
        auto ret = new AdventureLayer();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    static CCScene* scene() {
        auto scene = CCScene::create();
        scene->addChild(AdventureLayer::create());
        return scene;
    }
};

class $modify(AdventureMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        g_playing = -1;

        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        this->addChild(menu);

        auto sprite = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_starsIcon_001.png", 1.f,
            CircleBaseColor::Green, CircleBaseSize::MediumAlt);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(AdventureMenu::onAdventure));
        button->setPosition({win.width - 32, win.height - 32});
        menu->addChild(button);
        return true;
    }

    void onAdventure(CCObject*) {
        CCDirector::get()->replaceScene(
            CCTransitionFade::create(.5f, AdventureLayer::scene()));
    }
};

class $modify(PlayLayer) {
    void levelComplete() {
        PlayLayer::levelComplete();
        int id = m_level->m_levelID.value();
        if (id != g_playing || m_isPracticeMode || m_isTestMode || levelDone(id)) return;
        Mod::get()->setSavedValue<bool>(fmt::format("done-{}", id), true);
        int coins = Mod::get()->getSavedValue<int>("coins", 0);
        Mod::get()->setSavedValue<int>("coins", coins + g_reward);
    }

    void onQuit() {
        bool fromMap = g_official && m_level->m_levelID.value() == g_playing;
        PlayLayer::onQuit();
        if (fromMap) {
            g_playing = -1;
            CCDirector::get()->replaceScene(
                CCTransitionFade::create(.5f, AdventureLayer::scene()));
        }
    }
};
