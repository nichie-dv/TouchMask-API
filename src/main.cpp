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

//An image file anywhere on disk.
std::shared_ptr<Bitmap> loadBitmapFile(asp::fs::Path const& path) {
    //Search cache first
    auto key = "file:" + path.string();
    if (auto iterator = s_bitmaps.find(key); iterator != s_bitmaps.end()) return iterator->second;

    auto bmp = std::make_shared<Bitmap>();
    if (auto data = file::readBinary(path)) {
        CCImage image;
        if (image.initWithImageData(data.unwrap().data(), static_cast<int>(data.unwrap().size()))) {
            bmp = toBitmap(image);
        }
    }
    if (bmp->alpha.empty()) log::warn("couldn't read {}", key.substr(5));

    //Add to cache
    s_bitmaps[key] = bmp;

    return bmp;
}

//Points to pixels for a texture (2x or 4x on high quality textures)
std::pair<float, float> pixelScale(CCTexture2D* texture) {
    auto pts = texture->getContentSize();
    return {
        pts.width > 0 ? texture->getPixelsWide() / pts.width : 1.0f,
        pts.height > 0 ? texture->getPixelsHigh() / pts.height : 1.0f,
    };
}

//The file a loaded texture came from (texture cache keys are file paths)
std::string texturePath(CCTexture2D* texture) {
    auto dict = CCTextureCache::sharedTextureCache()->m_pTextures;

    if (!dict || !texture) return "";

    for (auto [key, value] : CCDictionaryExt<std::string, CCTexture2D*>(dict)) {
        if (value == texture) return key;
    }

    return "";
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
constexpr const char* KEY = "touchmask";


//Returns the mask for a node if one exists
Mask* maskOf(CCNode* node) {
    return node ? typeinfo_cast<Mask*>(node->getUserObject(KEY)) : nullptr;
}

//Returns the sprite of a masked node
CCSprite* maskSprite(CCNode* node) {
    if (auto item = typeinfo_cast<CCMenuItemSprite*>(node)) {
        return typeinfo_cast<CCSprite*>(item->getNormalImage());
    }
    return typeinfo_cast<CCSprite*>(node);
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

//Determines if a point is solid on the node's own sprite
bool spriteSolid(CCSprite* sprite, CCPoint world, uint8_t minAlpha) {
    auto texture = sprite->getTexture();
    if (!texture) return true; //no pixels of its own (e.g. ButtonSprite): keep the rect

    auto path = texturePath(texture);
    if (path.empty()) return true; //unknown pixels, falls back to vanilla

    auto bmp = loadBitmap(path);
    if (bmp->alpha.empty()) return true;

    //point inside the drawn trimmed frame in points
    auto local = sprite->convertToNodeSpace(world);
    auto rect = sprite->getTextureRect(); //in the texture, points
    auto touch = local - sprite->getOffsetPosition();

    //out of bounds
    if (touch.x < 0 || touch.y < 0 || touch.x >= rect.size.width || touch.y >= rect.size.height) return false;

    //apply flips
    if (sprite->isFlipX()) touch.x = rect.size.width - touch.x;
    if (sprite->isFlipY()) touch.y = rect.size.height - touch.y;

    //get pixel and check if its solid
    auto [sx, sy] = pixelScale(texture);

    return regionSolid(
        *bmp,
        rect,
        sprite->isTextureRectRotated(),
        touch,
        sx,
        sy,
        minAlpha
    );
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
    if (auto sprite = maskSprite(node)) 
        return spriteSolid(
            sprite,
            world,
            limit(mask->threshold)
        );

    return inRect(node, world); //vanilla fallback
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

    auto sprite = typeinfo_cast<CCMenuItemSprite*>(item) ? static_cast<CCMenuItemSprite*>(item)->getNormalImage() : nullptr;
    if (!sprite) return out;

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
        auto path = texturePath(texture);
        auto bmp = path.empty() ? nullptr : loadBitmap(path);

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

    auto bmp = loadBitmapFile(file);
    if (bmp->alpha.empty()) {
        return Err(fmt::format("couldn't read the image file {}", file.string()));
    }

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
