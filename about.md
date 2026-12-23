# TouchMask API


## <cy>This is an API Mod, it is for developers only!</c>

Buttons that only respond where their sprite <cg>isn't transparent</c>.

Normally a button responds <cr>anywhere in its rectangle</c> (which isn't great if you want a funky shaped button). With <cy>TouchMask</c>, a button only responds <cg>where its art is solid</c>. Touches on transparent parts <cl>fall through</c> to whatever is underneath. That makes <co>round, diagonal, split or irregular</c> buttons behave the way they look.

## For developers

Add it to your `mod.json` dependencies:

```json
"nichie.touchmask-api": { "version": ">=v1.0.2", "required": false }
```

Example:

```cpp
#include <nichie.touchmask-api/TouchMask.hpp>

//Mask a button by its own sprite: alpha below 50% doesn't respond
touchmask::setMask(button);
touchmask::setMask(button, 0.3f); //or pick the threshold

//or by a separate mask image, stretched over the button:
//a sprite frame, a game image, or one of your mod's resources
touchmask::setMask(button, "GJ_likeBtn_001.png");
touchmask::setMask(button, "my-mask.png"_spr);

//or by an image file anywhere on disk (not reccomended, but supported)
touchmask::setMask(button, Mod::get()->getConfigDir() / "mask.png");

//back to a normal rectangle
touchmask::removeMask(button);

//your own touch handling (outside a CCMenu)
if (touchmask::containsPoint(node, touch->getLocation())) {
    //do stuff when hit...
}

//the same functions return a Result in touchmask::result if you want to handle errors yourself
if (auto res = touchmask::result::setMask(button, 0.5f); res.isErr()) {
    log::warn("{}", res.unwrapErr());
}
```

- **<cy>Supported buttons:</c>** `CCMenuItemSpriteExtra`, `CCMenuItemSprite`, `CCMenuItemImage`, `CCMenuItemToggler`, `CCMenuItemToggle`, `CCMenuItemLabel` and `geode::Button` are handled <cg>automatically</c>. A touch picks the topmost button whose mask is solid there. Any other node can use `containsPoint`.

- **<cy>Everything a button draws counts:</c>** backgrounds, labels and icons, so `ButtonSprite` buttons work too. Toggles follow whichever state is showing.

- **<cy>Sprite sheets work:</c>** rotated and trimmed frames, flips, scale and rotation are all accounted for.

- **<cy>Split buttons:</c>** masked buttons placed *inside* another button's sprite (for example the two halves of one button) are picked by which part you touch. Touching a transparent gap between them <cr>does nothing</c>.

- **<cy>Threshold:</c>** defaults to `0.5`. Anti-aliased edges are partly transparent.

- **<cy>Errors</c>** (like a misspelled image name) are logged as warnings under your mod's name.