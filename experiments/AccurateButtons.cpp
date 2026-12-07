//Fun little experiment that makes (almost) every button in the game have an accurate-ish hitbox
#include <Geode/Geode.hpp>


#include "../include/TouchMask.hpp"

using namespace geode::prelude;

//Buttons that already have a mask (e.g. a custom image from another mod) are left alone
//(this peeks at TouchMask's own storage, fine for an experiment living inside the API)
static bool hasMask(CCNode* node) {
    return node->getUserObject("touchmask") != nullptr;
}

//Text-only buttons are skipped: with a mask, taps between the letters would fall through
//(Geode has no typeinfo for CCMenuItemLabel on iOS, so there they aren't skipped)
static bool textOnly(CCNode* node) {
#ifdef GEODE_IS_IOS
    return false;
#else
    return typeinfo_cast<CCMenuItemLabel*>(node) != nullptr;
#endif
}


//Every menu button (CCMenuItemSpriteExtra, toggles, ...) gets masked when it's added to a CCMenu
#include <Geode/modify/CCMenu.hpp>
class $modify(AccurateMenu, CCMenu) {
    void addChild(CCNode* child, int zOrder, int tag) {
        CCMenu::addChild(child, zOrder, tag);

        if (typeinfo_cast<CCMenuItem*>(child) && !hasMask(child) && !textOnly(child)) {
            touchmask::setMask(child);
        }
    }
};


//geode::Button isn't in a CCMenu: mask it when it registers for touches (in its onEnter)
//It's Geode's own class, so hook the exported function directly instead of $modify
static void registerButton(SharedButtonHandler* self, geode::Button* button) {
    self->registerButton(button); //calls the original

    if (button && !hasMask(button)) touchmask::setMask(button);
}

$execute {
    auto res = Mod::get()->hook(
        reinterpret_cast<void*>(addresser::getNonVirtual(&SharedButtonHandler::registerButton)),
        &registerButton,
        "geode::SharedButtonHandler::registerButton"
    );
    if (res.isErr()) log::error("couldn't hook geode::Button: {}", res.unwrapErr());
}
