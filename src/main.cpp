#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>

using namespace geode::prelude;

// Mundo 1: IDs de niveles oficiales. El ultimo es el jefe.
static constexpr int LEVELS[] = {1, 2, 3, 4, 5};
static constexpr int COUNT = 5;
static int g_node = -1; // nodo que se esta jugando (-1 = ninguno)

class AdventureLayer : public CCLayer {
protected:
    bool init() override {
        if (!CCLayer::init()) return false;
        this->setKeypadEnabled(true);

        auto win = CCDirector::get()->getWinSize();
        int done = Mod::get()->getSavedValue<int>("done", 0);
        int coins = Mod::get()->getSavedValue<int>("coins", 0);

        this->addChild(CCLayerGradient::create({20, 10, 60, 255}, {0, 100, 140, 255}));

        auto title = CCLabelBMFont::create("MUNDO 1", "goldFont.fnt");
        title->setPosition({win.width / 2, win.height - 30});
        this->addChild(title);

        auto coinLabel = CCLabelBMFont::create(fmt::format("Monedas: {}", coins).c_str(), "bigFont.fnt");
        coinLabel->setScale(.5f);
        coinLabel->setPosition({win.width - 70, win.height - 20});
        this->addChild(coinLabel);

        auto path = CCDrawNode::create();
        this->addChild(path);

        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        this->addChild(menu);

        CCPoint previous;
        for (int i = 0; i < COUNT; i++) {
            CCPoint pos = {
                win.width * (.12f + .19f * i),
                win.height * (i % 2 ? .62f : .38f)
            };
            if (i > 0) {
                float alpha = i <= done ? 1.f : .25f;
                path->drawSegment(previous, pos, 3.f, {1.f, 1.f, 1.f, alpha});
            }
            previous = pos;

            bool boss = i == COUNT - 1;
            char const* texture = "GJ_button_04.png";            // bloqueado
            if (i < done) texture = "GJ_button_02.png";          // completado
            else if (i == done) texture = boss ? "GJ_button_06.png" : "GJ_button_01.png";

            auto text = boss ? std::string("JEFE") : std::to_string(i + 1);
            auto sprite = ButtonSprite::create(text.c_str(), "bigFont.fnt", texture, .8f);
            auto button = CCMenuItemSpriteExtra::create(
                sprite, this, menu_selector(AdventureLayer::onNode));
            button->setTag(i);
            button->setPosition(pos);
            menu->addChild(button);
        }

        if (done >= COUNT) {
            auto label = CCLabelBMFont::create("Mundo completado!", "goldFont.fnt");
            label->setPosition({win.width / 2, 40});
            this->addChild(label);
        }

        auto back = CCMenuItemSpriteExtra::create(
            CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
            this, menu_selector(AdventureLayer::onBack));
        back->setPosition({25, win.height - 25});
        menu->addChild(back);

        return true;
    }

    void onNode(CCObject* sender) {
        int i = sender->getTag();
        if (i > Mod::get()->getSavedValue<int>("done", 0)) {
            FLAlertLayer::create("Bloqueado", "Completa el nivel anterior.", "OK")->show();
            return;
        }
        g_node = i;
        auto level = GameLevelManager::get()->getMainLevel(LEVELS[i], false);
        CCDirector::get()->replaceScene(
            CCTransitionFade::create(.5f, PlayLayer::scene(level, false, false)));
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

// Boton en el menu principal
class $modify(AdventureMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        g_node = -1;

        // Menu propio arriba a la derecha (no necesita Node IDs)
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
    // Desbloquea el siguiente nodo (no cuenta en practica ni con StartPos)
    void levelComplete() {
        PlayLayer::levelComplete();
        if (g_node < 0 || m_isPracticeMode || m_isTestMode) return;

        int done = Mod::get()->getSavedValue<int>("done", 0);
        if (g_node != done) return; // ya estaba completado

        int coins = Mod::get()->getSavedValue<int>("coins", 0);
        int reward = g_node == COUNT - 1 ? 30 : 10;
        Mod::get()->setSavedValue<int>("done", done + 1);
        Mod::get()->setSavedValue<int>("coins", coins + reward);
    }

    // Al salir, regresa al mapa en vez del selector de niveles
    void onQuit() {
        bool fromMap = g_node >= 0;
        g_node = -1;
        PlayLayer::onQuit();
        if (fromMap) {
            CCDirector::get()->replaceScene(
                CCTransitionFade::create(.5f, AdventureLayer::scene()));
        }
    }
};
