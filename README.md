![Mod Version](https://api.geode-sdk.org/v1/mods/nichie.touchmask-api/status_badge?stat=version)
![Downloads](https://api.geode-sdk.org/v1/mods/nichie.touchmask-api/status_badge?stat=downloads)
![GD Version](https://api.geode-sdk.org/v1/mods/nichie.touchmask-api/status_badge?stat=gd_version)
![Geode Version](https://api.geode-sdk.org/v1/mods/nichie.touchmask-api/status_badge?stat=geode_version)

# TouchMask API

<img src="logo.png" width="150" alt="TouchMask API logo"/>

Buttons that only respond where their sprite isn't transparent. Touches on transparent parts fall through to whatever is underneath, so round, star-shaped or split buttons behave the way they look.

## Usage

Add it to your `mod.json`:

```json
"dependencies": {
    "nichie.touchmask-api": { "version": ">=v1.0.0", "required": false }
}
```

If TouchMask isn't installed, the calls do nothing and buttons keep their normal rect.

```cpp
#include <nichie.touchmask-api/TouchMask.hpp>

//mask a button by its own sprite
touchmask::setMask(btn);
touchmask::setMask(btn, 0.8f); //custom alpha threshold (default 0.5)

//or by another image: a sprite frame, game image or resource
touchmask::setMask(btn, "GJ_likeBtn_001.png");
touchmask::setMask(btn, "my-mask.png"_spr);

//or by a file on disk (not reccomended)
touchmask::setMask(btn, Mod::get()->getConfigDir() / "mask.png");

//back to a normal rectangle
touchmask::removeMask(btn);

//for your own touch handling outside a CCMenu
if (touchmask::containsPoint(node, touch->getLocation())) { /* hit */ }
```

## Supported types

These are handled automatically once masked:

| Type | Masked by |
|---|---|
| `CCMenuItemSpriteExtra`, `CCMenuItemSprite`, `CCMenuItemImage` | its normal image |
| `CCMenuItemToggler` | whichever of the on/off buttons is showing |
| `CCMenuItemToggle` | the selected item |
| `CCMenuItemLabel` | its label (taps between letters fall through) |
| `geode::Button` | its display node |

Everything a button draws counts (backgrounds, labels and icons), so `ButtonSprite` buttons work too. Anything else can use `containsPoint` in its own touch handling.

Masked buttons placed inside another button's sprite work as split buttons (a touch picks the part under it).

Errors are logged for you. To handle them yourself, use the same functions in `touchmask::result`, which return a `geode::Result`.

## Building

```sh
geode build
```
hopeully
