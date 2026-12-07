#pragma once

/*
Can create a CCNode with a touch area that isnt just a rectangle. A simple example of all functions is as follows:

#include <Geode/Geode.hpp>

#include <nichie.touchmask-api/TouchMask.hpp>

using namespace geode::prelude;

//containsPoint: your own touch handling - for a sprite that isn't in a CCMenu
class TapLayer : public CCLayer {
    CCSprite* m_star = nullptr;

public:
    static TapLayer* create() {
        auto ret = new TapLayer();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }

    bool init() override {
        if (!CCLayer::init()) return false;

        m_star = CCSprite::create("star-button.png"_spr)
        m_star->setPosition({ 60, 60 });
        this->addChild(m_star);
        touchmask::setMask(m_star);

        this->setTouchEnabled(true);
        this->setTouchMode(kCCTouchesOneByOne);
        return true;
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (touchmask::containsPoint(m_star, touch->getLocation())) {
            log::info("touched the star");
            return true; //claim the touch
        }
        return false; //let it pass through
    }
};

#include <Geode/modify/MenuLayer.hpp>
class $modify(MyMenuLayer, MenuLayer) {
    struct Fields {
        CCMenuItemSpriteExtra* roundBtn = nullptr;
        bool masked = true;
    };

    bool init() {
        if (!MenuLayer::init()) return false;

        auto menu = CCMenu::create();
        menu->setPosition({ 0, 0 });
        this->addChild(menu);

        //1. mask by the button's own sprite (threshold defaults to 0.5)
        auto roundSpr = CCSprite::create("round-button.png"_spr);
        auto roundBtn = CCMenuItemSpriteExtra::create(roundSpr, this, menu_selector(MyMenuLayer::onRound));
        roundBtn->setPosition({100, 100});
        menu->addChild(roundBtn);
        m_fields->roundBtn = roundBtn;

        touchmask::setMask(roundBtn);

        //2. mask by a sprite frame from one of the game's sprite sheets
        auto likeBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Like"), this, menu_selector(MyMenuLayer::onOther));
        likeBtn->setPosition({200, 100});
        menu->addChild(likeBtn);
        touchmask::setMask(likeBtn, "GJ_likeBtn_001.png");

        //3. mask by a game image or one of your resources, with a custom threshold
        auto plainBtn = CCMenuItemSpriteExtra::create(CCSprite::create("GJ_button_01.png"), this, menu_selector(MyMenuLayer::onOther));
        plainBtn->setPosition({300, 100});
        menu->addChild(plainBtn);
        touchmask::setMask(plainBtn, "my-mask.png"_spr, 0.3f);

        //4. mask by a file on disk, falling back to the button's own sprite
        auto customBtn = CCMenuItemSpriteExtra::create(CCSprite::create("custom.png"_spr), this, menu_selector(MyMenuLayer::onOther));
        customBtn->setPosition({400, 100});
        menu->addChild(customBtn);
        if (!touchmask::setMask(customBtn, Mod::get()->getConfigDir() / "custom-mask.png")) {
            touchmask::setMask(customBtn);
        }

        //5. a split button: masked halves INSIDE the parent button's sprite
        auto bodySpr = CCSprite::create("split-body.png"_spr);
        auto body = CCMenuItemSpriteExtra::create(bodySpr, this, nullptr);
        body->setPosition({250, 200});
        menu->addChild(body);

        auto left = CCMenuItemSpriteExtra::create(CCSprite::create("half-left.png"_spr), this, menu_selector(MyMenuLayer::onOther));
        auto right = CCMenuItemSpriteExtra::create(CCSprite::create("half-right.png"_spr), this, menu_selector(MyMenuLayer::onOther));
        left->setPosition(bodySpr->getContentSize() / 2);
        right->setPosition(bodySpr->getContentSize() / 2);
        bodySpr->addChild(left);
        bodySpr->addChild(right);
        touchmask::setMask(left);
        touchmask::setMask(right);

        //6. a plain sprite outside any menu, see TapLayer above
        this->addChild(TapLayer::create());

        return true;
    }

    //removeMask: clicking the round button switches its mask off and on
    void onRound(CCObject*) {
        if (m_fields->masked) touchmask::removeMask(m_fields->roundBtn);
        else touchmask::setMask(m_fields->roundBtn);
        m_fields->masked = !m_fields->masked;
    }

    void onOther(CCObject*) {}
};

Errors are logged for you (and nothing happens if TouchMask isn't installed).
For the error itself, use the touchmask::result versions instead:

if (auto res = touchmask::result::setMask(roundBtn, 0.5f); res.isErr()) {
    log::warn("TouchMask unavailable: {}", res.unwrapErr()); //e.g. not installed (impossible)
}
*/


#include <Geode/Result.hpp>
#include <Geode/cocos/cocoa/CCGeometry.h>
#include <Geode/loader/Loader.hpp>
#include <Geode/loader/Log.hpp>

#include <asp/fs/Path.hpp>

#include <string>

namespace cocos2d {
    class CCNode;
}

#ifdef MY_MOD_ID
    #undef MY_MOD_ID
#endif
#define MY_MOD_ID "nichie.touchmask-api"
#include <Geode/loader/EventExport.hpp>

namespace touchmask {
    //The exported functions. Same as below, but they return the error
    //instead of logging it (including when TouchMask isn't installed)
    namespace result {
        GEODE_EVENT_EXPORT(geode::Result<>, setMask, (cocos2d::CCNode* node, float threshold), (node, threshold));
        GEODE_EVENT_EXPORT(geode::Result<>, setMask, (cocos2d::CCNode* node, std::string image, float threshold), (node, image, threshold));
        GEODE_EVENT_EXPORT(geode::Result<>, setMask, (cocos2d::CCNode* node, asp::fs::Path file, float threshold), (node, file, threshold));
        GEODE_EVENT_EXPORT(geode::Result<>, removeMask, (cocos2d::CCNode* node), (node));
        GEODE_EVENT_EXPORT(geode::Result<bool>, containsPoint, (cocos2d::CCNode* node, cocos2d::CCPoint point), (node, point));

        //Converts to std::string
        inline geode::Result<> setMask(cocos2d::CCNode* node, char const* image, float threshold) {
            return setMask(node, std::string(image), threshold);
        }
    }

    namespace detail {
        //Logs real problems, but stays quiet when TouchMask just isn't installed
        inline bool report(geode::Result<> const& res) {
            if (res.isErr() && geode::Loader::get()->isModLoaded(MY_MOD_ID)) {
                geode::log::warn("TouchMask: {}", res.unwrapErr());
            }
            return res.isOk();
        }
    }

    //Sets mask to the node's own sprite: everything it draws (backgrounds, labels, icons)
    //Works with CCMenuItemSprite(Extra), CCMenuItemImage, CCMenuItemToggler, CCMenuItemToggle,
    //CCMenuItemLabel and geode::Button (plus any node via containsPoint)
    //threshold: alpha threshold
    //Returns true if the mask was applied (fine to ignore)
    inline bool setMask(cocos2d::CCNode* node, float threshold = 0.5f) {
        return detail::report(result::setMask(node, threshold));
    }

    //Sets the mask to a resource, sprite name, or sprite frame name (autodetects).
    //Frame Name -> Sprite Name -> Resource -> nullptr
    inline bool setMask(cocos2d::CCNode* node, std::string image, float threshold = 0.5f) {
        return detail::report(result::setMask(node, std::move(image), threshold));
    }

    //Converts to std::string
    inline bool setMask(cocos2d::CCNode* node, char const* image, float threshold = 0.5f) {
        return setMask(node, std::string(image), threshold);
    }

    //Sets the mask to an image from a filepath. Not reccomended but supported.
    inline bool setMask(cocos2d::CCNode* node, asp::fs::Path file, float threshold = 0.5f) {
        return detail::report(result::setMask(node, std::move(file), threshold));
    }

    //Remove mask from the node
    inline bool removeMask(cocos2d::CCNode* node) {
        return detail::report(result::removeMask(node));
    }

    //Checks if point exists in the node's area created by it's mask
    //(false if TouchMask isn't installed)
    inline bool containsPoint(cocos2d::CCNode* node, cocos2d::CCPoint point) {
        return result::containsPoint(node, point).unwrapOr(false);
    }
}

#undef MY_MOD_ID
