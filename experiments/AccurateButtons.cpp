//Fun little experiment that makes (almost) every button in the game have an accurate-ish hitbox
#include <Geode/Geode.hpp>


#include "../include/TouchMask.hpp"

using namespace geode::prelude;

#include <Geode/modify/CCMenuItemSpriteExtra.hpp>
class $modify(AccurateButton, CCMenuItemSpriteExtra) {
    bool init(CCNode* sprite, CCNode* selectedSprite, CCObject* target, SEL_MenuHandler callback) {
        if (!CCMenuItemSpriteExtra::init(sprite, selectedSprite, target, callback)) return false;

        touchmask::setMask(this);
        return true;
    }
};