//TouchMask API: buttons that only respond where their sprite isn't transparent (with a threshold)
//See include/TouchMask.hpp for the public API.

#include <Geode/Geode.hpp>


#define GEODE_DEFINE_EVENT_EXPORTS
#include "../include/TouchMask.hpp"

#include <unordered_map>

using namespace geode::prelude;




/* Alpha bitmaps of image files */

struct Bitmap {
    int width = 0, height = 0;
    std::vector<uint8_t> alpha;

    uint8_t at(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0;
        return alpha[static_cast<size_t>(y) * width + x];
    }
};

//static cache of bitmaps
std::unordered_map<std::string, std::shared_ptr<Bitmap>> s_bitmaps;

std::shared_ptr<Bitmap> toBitmap(CCImage& image) {
    auto bmp = std::make_shared<Bitmap>();
    if (!image.getData() || image.getBitsPerComponent() != 8) return bmp;

    bmp->width = image.getWidth();
    bmp->height = image.getHeight();

    int channels = image.hasAlpha() ? 4 : 3;
    auto data = image.getData();

    bmp->alpha.resize(static_cast<size_t>(bmp->width) * bmp->height);

    for (size_t i = 0; i < bmp->alpha.size(); i++) {
        bmp->alpha[i] = channels == 4 ? data[i * 4 + 3] : 255;
    }

    return bmp;
}

//An image found the way CCSprite::create finds it:
//search the paths (game resources, mod resources, etc) and the texture quality suffix
std::shared_ptr<Bitmap> loadBitmap(std::string const& name) {
    //Search cache first
    auto full = std::string(CCFileUtils::sharedFileUtils()->fullPathForFilename(name.c_str(), false));
    if (auto iterator = s_bitmaps.find(full); iterator != s_bitmaps.end()) return iterator->second;

    CCImage image;
    auto bmp = image.initWithImageFile(full.c_str()) ? toBitmap(image) : std::make_shared<Bitmap>();

    if (bmp->alpha.empty()) log::warn("couldn't read {}", full);
    
    //Add to cache
    s_bitmaps[full] = bmp;

    return bmp;
}

//An image file anywhere on disk
Result<std::shared_ptr<Bitmap>> loadBitmapFile(asp::fs::Path const& path) {
    //Search cache first
    auto key = "file:" + path.string();
    if (auto iterator = s_bitmaps.find(key); iterator != s_bitmaps.end()) return Ok(iterator->second);

    auto data = file::readBinary(path);
    if (data.isErr()) {
        return Err(fmt::format("couldn't read the image file {}: {}", path.string(), data.unwrapErr()));
    }
    auto bytes = std::move(data).unwrap();

    if (bytes.empty() || bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return Err(fmt::format("the image file {} is empty or too large", path.string()));
    }

    CCImage image;
    if (!image.initWithImageData(bytes.data(), static_cast<int>(bytes.size()))) {
        return Err(fmt::format("the file {} isn't a readable image", path.string()));
    }

    auto bmp = toBitmap(image);
    if (bmp->alpha.empty()) {
        return Err(fmt::format("the image {} has an unsupported pixel format", path.string()));
    }

    //Add to cache
    s_bitmaps[key] = bmp;

    return Ok(bmp);
}

//Points to pixels for a texture (2x or 4x on high quality textures)
std::pair<float, float> pixelScale(CCTexture2D* texture) {
    auto pts = texture->getContentSize();
    return {
        pts.width > 0 ? texture->getPixelsWide() / pts.width : 1.0f,
        pts.height > 0 ? texture->getPixelsHigh() / pts.height : 1.0f,
    };
}

//static cache of which file each texture came from, and its pixels
struct TextureEntry {
    std::string path;
    std::shared_ptr<Bitmap> bitmap;
};
std::unordered_map<CCTexture2D*, TextureEntry> s_textures;

//The pixels of a loaded texture, read from the file it came from (texture cache keys are file paths)
//nullptr if it wasn't loaded from a file (e.g. made at runtime)
std::shared_ptr<Bitmap> textureBitmap(CCTexture2D* texture) {
    auto dict = CCTextureCache::sharedTextureCache()->m_pTextures;

    if (!dict || !texture) return nullptr;

    //cached, as long as the texture cache still has this texture under that path
    //(a freed texture's address can be reused by a different texture)
    if (auto iterator = s_textures.find(texture); iterator != s_textures.end()) {
        if (dict->objectForKey(iterator->second.path) == texture) return iterator->second.bitmap;
        s_textures.erase(iterator);
    }

    for (auto [key, value] : CCDictionaryExt<std::string_view, CCTexture2D*>(dict)) {
        if (value == texture) {
            std::string path(key);

            auto bmp = loadBitmap(path);
            s_textures[texture] = { std::move(path), bmp };

            return bmp;
        }
    }

    return nullptr;
}




/* Masks attached to nodes */

class Mask : public CCObject {
public:
    float threshold = 0.5f;
    std::shared_ptr<Bitmap> bitmap;

    //Sprite sheet params
    CCRect rect;
    bool rotated = false;
    CCSize original;
    CCPoint trim; //bottom left corner of the trimmed sprite frame

    //Sprite sheet quality multipliers
    float sx = 1.0f;
    float sy = 1.0f;

    static Mask* create() {
        auto ret = new Mask();
        ret->autorelease();
        return ret;
    }
};


//ID key for mask objects
constexpr const char* KEY = "touchmask"_spr;


//Returns the mask for a node if one exists
Mask* maskOf(CCNode* node) {
    return node ? typeinfo_cast<Mask*>(node->getUserObject(KEY)) : nullptr;
}

//The node that draws a button, whose pixels a mask of its own sprite tests
//(member variables instead of getters where a getter has no address on some platforms)
CCNode* displayNode(CCNode* node) {
    if (!node) return nullptr;

    //GD toggles (whichever of the on/off buttons is showing)
    if (auto toggler = typeinfo_cast<CCMenuItemToggler*>(node)) {
        auto shown = toggler->m_onButton && toggler->m_onButton->isVisible() ? toggler->m_onButton : toggler->m_offButton;
        return shown ? displayNode(shown) : nullptr;
    }

    //CCMenuItemSprite, CCMenuItemImage, CCMenuItemSpriteExtra
    if (auto item = typeinfo_cast<CCMenuItemSprite*>(node)) return item->getNormalImage();

    //CCMenuItemLabel and CCMenuItemToggle need no case - a label item's label is its child, and a
    //toggle keeps only its selected item as a child, so testing the node itself finds the same
    //sprites (and they can't be typeinfo_cast on iOS)
    if (auto button = typeinfo_cast<geode::Button*>(node)) return button->getDisplayNode();

    //anything else draws itself (a sprite, or a node with sprites in it)
    return node;
}

uint8_t limit(float threshold) {
    return static_cast<uint8_t>(std::clamp(threshold, 0.0f, 1.0f) * 255.0f);
}

//Gets the touch at a point on the bitmap and determines if it's alpha is >= the threshold
bool regionSolid(Bitmap const& bmp, CCRect const& rect, bool rotated, CCPoint touch, float sx, float sy, uint8_t minAlpha) {
    //out of bounds
    if (touch.x < 0 || touch.y < 0 || touch.x >= rect.size.width || touch.y >= rect.size.height) return false;

    float tx, ty;
    if (rotated) {
        tx = rect.origin.x + touch.y;
        ty = rect.origin.y + touch.x;
    } else {
        tx = rect.origin.x + touch.x;
        ty = rect.origin.y + (rect.size.height - touch.y);
    }

    return bmp.at(static_cast<int>(tx * sx), static_cast<int>(ty * sy)) >= minAlpha;
}

//Is world point in the node
bool inRect(CCNode* node, CCPoint world) {
    auto local = node->convertToNodeSpace(world);
    auto size = node->getContentSize();

    return
        local.x >= 0 &&
        local.y >= 0 &&
        local.x < size.width &&
        local.y < size.height;
}

enum class Pixel { Solid, Clear, Unknown };

//Determines if a point is on a solid pixel of a sprite, as drawn (frame, flips and opacity)
Pixel spritePixel(CCSprite* sprite, CCPoint world, uint8_t minAlpha) {
    auto texture = sprite->getTexture();
    if (!texture) return Pixel::Unknown;

    auto bmp = textureBitmap(texture);
    if (!bmp || bmp->alpha.empty()) return Pixel::Unknown; //made at runtime or unreadable

    //a faded sprite needs more alpha to look as solid: alpha * opacity / 255 >= minAlpha
    int opacity = sprite->getDisplayedOpacity();
    if (opacity == 0) return Pixel::Clear;
    int needed = (minAlpha * 255 + opacity - 1) / opacity;
    if (needed > 255) return Pixel::Clear;

    //point inside the drawn trimmed frame in points
    auto local = sprite->convertToNodeSpace(world);
    auto rect = sprite->getTextureRect(); //in the texture, points
    auto touch = local - sprite->getOffsetPosition();

    //apply flips
    if (sprite->isFlipX()) touch.x = rect.size.width - touch.x;
    if (sprite->isFlipY()) touch.y = rect.size.height - touch.y;

    //get pixel and check if its solid
    auto [sx, sy] = pixelScale(texture);

    bool solid = regionSolid(
        *bmp,
        rect,
        sprite->isTextureRectRotated(),
        touch,
        sx,
        sy,
        static_cast<uint8_t>(needed)
    );
    return solid ? Pixel::Solid : Pixel::Clear;
}

//Determines if a point is solid on anything a node draws (itself and its visible children)
//nullopt if nothing there has pixels to test
std::optional<bool> drawnSolid(CCNode* node, CCPoint world, uint8_t minAlpha) {
    if (!node || !node->isVisible()) return std::nullopt;

    std::optional<bool> result;

    if (auto sprite = typeinfo_cast<CCSprite*>(node); sprite && sprite->getTexture()) {
        auto pixel = spritePixel(sprite, world, minAlpha);
        if (pixel == Pixel::Solid) return true;

        //pixels that can't be read count as the sprite's rect
        if (pixel == Pixel::Unknown && inRect(sprite, world)) return true;

        result = false;
    }

    if (auto children = node->getChildren()) {
        for (auto child : CCArrayExt<CCNode*>(children)) {
            auto childResult = drawnSolid(child, world, minAlpha);
            
            if (childResult == true) return true;
            if (childResult) result = false;
        }
    }

    return result;
}

//Same as spriteSolid but for a seperate image, not the node's own sprite
bool imageSolid(CCNode* node, Mask* mask, CCPoint world) {
    auto bmp = mask->bitmap;
    if (!bmp || bmp->alpha.empty()) return true;

    auto size = node->getContentSize();
    if (size.width <= 0 || size.height <= 0) return false;

    //node space -> the image's full size -> inside its trimmed region
    auto local = node->convertToNodeSpace(world);
    CCPoint touch{
        local.x / size.width * mask->original.width,
        local.y / size.height * mask->original.height
    };

    return regionSolid(
        *bmp,
        mask->rect,
        mask->rotated,
        touch - mask->trim,
        mask->sx,
        mask->sy,
        limit(mask->threshold)
    );
}

//Determines whether a world point hits the node in respect to it's mask
bool hits(CCNode* node, CCPoint world) {
    auto mask = maskOf(node);

    //vanilla
    if (!mask) return inRect(node, world);

    //a mask only shrinks the rect, so anything outside it misses
    //(this also keeps the "unknown pixels" fallbacks inside the rect)
    if (!inRect(node, world)) return false;

    //has a specific mask
    if (mask->bitmap)
        return imageSolid(
            node,
            mask,
            world
        );

    //has a mask of it's own sprite
    //(nothing with pixels to test keeps the rect)
    return drawnSolid(
        displayNode(node),
        world,
        limit(mask->threshold)
    ).value_or(true);
}



/* Picking buttons in a CCMenu */

//Is a node able to be touched
bool usable(CCNode* node) {
    auto item = typeinfo_cast<CCMenuItem*>(node);
    return item && item->isVisible() && item->isEnabled();
}

//Children from the top of the draw order down
std::vector<CCNode*> topFirst(CCNode* parent) {
    std::vector<CCNode*> out;

    if (!parent || !parent->getChildren()) return out;

    for (auto child : CCArrayExt<CCNode*>(parent->getChildren())) out.push_back(child);

    //cocos keeps children sorted by z order and draws later ones on top:
    //sort the same way then reverse
    std::stable_sort(out.begin(), out.end(), [](CCNode* a, CCNode* b) {
        return a->getZOrder() < b->getZOrder();
    });
    std::reverse(out.begin(), out.end());

    return out;
}

//Masked buttons placed inside a button's sprite (sub-buttons)
std::vector<CCNode*> maskedSubButtons(CCNode* item) {
    std::vector<CCNode*> out;

    auto sprite = displayNode(item);
    if (!sprite || sprite == item) return out;

    for (auto child : topFirst(sprite)) {
        if (typeinfo_cast<CCMenuItem*>(child) && maskOf(child)) out.push_back(child);
    }

    return out;
}

//Check if the menu has any masks
bool menuUsesMasks(CCMenu* menu) {
    for (auto child : CCArrayExt<CCNode*>(menu->getChildren())) {
        if (maskOf(child) || !maskedSubButtons(child).empty()) return true;
    }

    return false;
}

//original is what cocos picked
//Only menus with masks are handled
CCMenuItem* pick(CCMenu* menu, CCTouch* touch, CCMenuItem* original) {
    if (!touch || !menu->getChildren() || !menuUsesMasks(menu)) return original;

    auto world = touch->getLocation();
    for (auto node : topFirst(menu)) {
        if (!usable(node) || !inRect(node, world)) continue;

        //for buttons that may be split into multiple parts
        auto subs = maskedSubButtons(node);
        if (!subs.empty()) {
            for (auto sub : subs) {
                if (usable(sub) && hits(sub, world)) return static_cast<CCMenuItem*>(sub);
            }
            return nullptr; //parent rect owns the touch so touches in empty spots wont leak to nodes below it
        }

        if (!maskOf(node) || hits(node, world)) return static_cast<CCMenuItem*>(node);
        // transparent here will fall through to the buttons below
    }

    return nullptr;
}


#include <Geode/modify/CCMenu.hpp>
class $modify(TouchMaskMenu, CCMenu) {
    CCMenuItem* itemForTouch(CCTouch* touch) {
        return pick(this, touch, CCMenu::itemForTouch(touch));
    }
    CCMenuItem* itemForTouch(CCTouch* touch, bool unk) {
        return pick(this, touch, CCMenu::itemForTouch(touch, unk));
    }
};




/* geode::Button */

//geode::Button handles its own touches (no CCMenu):
//when touching and while dragging, goes through SharedButtonHandler::containsTouch
bool buttonContainsTouch(geode::Button* button, CCTouch* touch) {
    //calls the original (the button's rect, touch multiplier and clipping)
    if (!geode::SharedButtonHandler::containsTouch(button, touch)) return false;

    if (!touch || !maskOf(button)) return true;
    return hits(button, touch->getLocation());
}

//geode::Button is Geode's own class, so hook exported function directly
$execute {
    auto res = Mod::get()->hook(
        reinterpret_cast<void*>(addresser::getNonVirtual(&geode::SharedButtonHandler::containsTouch)),
        &buttonContainsTouch,
        "geode::SharedButtonHandler::containsTouch"
    );
    if (res.isErr()) log::error("couldn't hook geode::Button, masks won't apply to it: {}", res.unwrapErr());
}




/* API */

//Set a node's mask to it's own sprite
Result<> touchmask::result::setMask(CCNode* node, float threshold) {
    if (!node) return Err("node is null");

    auto mask = Mask::create();
    mask->threshold = threshold;
    node->setUserObject(KEY, mask);
    return Ok();
}

//A mask using a whole bitmap (a plain image file)
Mask* wholeImageMask(std::shared_ptr<Bitmap> bmp, float threshold) {
    auto mask = Mask::create();
    mask->threshold = threshold;
    mask->bitmap = bmp;
    mask->rect = CCRect(0, 0, bmp->width, bmp->height);
    mask->original = CCSize(bmp->width, bmp->height);
    return mask;
}

//Set a node's mask to a specified image
Result<> touchmask::result::setMask(CCNode* node, std::string image, float threshold) {
    if (!node) return Err("node is null");

    //check if the sprite exists as a frame
    if (auto frame = CCSpriteFrameCache::sharedSpriteFrameCache()->spriteFrameByName(image.c_str())) {
        auto texture = frame->getTexture();
        auto bmp = textureBitmap(texture);

        if (!bmp || bmp->alpha.empty()) {
            return Err(fmt::format("couldn't read the pixels of the sprite frame {}", image));
        }

        auto mask = Mask::create();
        mask->threshold = threshold;
        mask->bitmap = bmp;
        mask->rect = frame->getRect();
        mask->rotated = frame->isRotated();
        mask->original = frame->getOriginalSize();

        //the same placement CCSprite uses for a trimmed frame
        mask->trim = frame->getOffset() + CCPoint(
            (mask->original.width - mask->rect.size.width) / 2,
            (mask->original.height - mask->rect.size.height) / 2
        );

        std::tie(mask->sx, mask->sy) = pixelScale(texture);
        node->setUserObject(KEY, mask);
        return Ok();
    }

    //otherwise an image file, found like CCSprite::create finds it
    auto bmp = loadBitmap(image);
    if (bmp->alpha.empty()) {
        return Err(fmt::format("couldn't find a sprite frame or image named {}", image));
    }

    node->setUserObject(KEY, wholeImageMask(bmp, threshold));
    return Ok();
}

//Set a node's mask to a file path specified
Result<> touchmask::result::setMask(CCNode* node, asp::fs::Path file, float threshold) {
    if (!node) return Err("node is null");

    GEODE_UNWRAP_INTO(auto bmp, loadBitmapFile(file));

    node->setUserObject(KEY, wholeImageMask(bmp, threshold));
    return Ok();
}

//Remove a node's mask (if one exists)
Result<> touchmask::result::removeMask(CCNode* node) {
    if (!node) return Err("node is null");
    
    node->setUserObject(KEY, nullptr);
    return Ok();
}

//Does a node contain the point specified
Result<bool> touchmask::result::containsPoint(CCNode* node, CCPoint point) {
    if (!node) return Err("node is null");
    return Ok(hits(node, point));
}
