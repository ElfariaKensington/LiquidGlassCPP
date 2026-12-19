#include "elements.hpp"
#include "image_renderer.inl"
#include "png_writer.hpp"
#include <cassert>
#include <chrono>
using namespace lg;

constexpr uint8_t colors[] = {255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,128};
static Image sample() {
    auto name = "sample-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".png";
    assert(writeRGBA8PNG(name,2,2,colors));
    auto image = loadImageFile(name);
    assert(std::filesystem::remove(name));
    assert(image && image.width()==2 && image.height()==2);
    assert(!loadImageFile(name));
    return image;
}
static void storage() {
    assert(!loadImage({}));
    assert(!Image::fromPixels(-1,1,colors));
    assert(!Image::fromPixels(2,2,colors,PixelFormat::RGBA8,7));
    assert(!Image::fromPixels(2,2,colors,PixelFormat::BGRA8,SIZE_MAX));
    auto image=sample();
    auto alias=image;
    detail::ImageCache<int> cache;
    int uploads=0;
    auto upload=[&](int& handle,const detail::ImageData& data) {
        ++uploads;
        handle=data.pixels[0];
        if (uploads==1) {
            assert(handle==255 && data.pixels[2]==0 && data.pixels[10]==255);
            assert(data.pixels[12]==128 && data.pixels[15]==128);
        } else {
            assert(handle==30 && data.pixels[2]==10 && data.pixels[8]==100);
        }
        return true;
    };
    assert(*cache.get(image,upload)==255);
    assert(!image.update({}));
    assert(*cache.get(alias,upload)==255 && uploads==1);
    const uint8_t bgra[] = {10,20,30,255, 0,0,0,0, 99,99,99,99, 0,0,200,128, 0,0,0,0};
    assert(image.update(bgra,PixelFormat::BGRA8,12));
    assert(*cache.get(alias,upload)==30 && uploads==2);
    const uint8_t premul[]={64,32,16,128};
    auto icon=Image::fromPixels(1,1,premul,PixelFormat::PremultipliedBGRA8);
    assert(*cache.get(icon,[](int& result,const auto& data){ result=data.pixels[0]; return true; })==16);
}

static void composition() {
    DrawList out;
    ElementContext ctx;
    auto image=sample();
    assert(!out.drawImage({}, {0,0,50,50}));
    assert(!out.drawImage(image,{0,0,50,50},{.source={0,1,2,2}}));
    out.uiMainRects.push_back({});
    assert(out.drawImage(image,{0,0,100,50}));
    out.uiMainRects.push_back({});
    assert(out.drawImage(image,{0,0,100,50},{.scale=ImageScale::Fill}));
    auto fill=detail::imageUniforms(out.images[1],100,50);
    assert(fill.uv.y==.25f && fill.uv.w==.5f);
    std::string order;
    detail::drawLayer(out.uiMainRects,out.images,ImageLayer::Main,{0,0,100,50},
        [&](auto rects){assert(rects.size()==1); order+='r';},
        [&](auto&,const auto& u){if (order=="r") assert(u.frame.x==25 && u.frame.z==50); order+='i';});
    assert(order=="riri");
    ViewHost host;
    View icon("icon",[&](const auto&,DrawList& list,Rect frame,ControlState){list.drawImage(image,frame);});
    icon.style.clipped=true;
    icon.style.opacity=.4f;
    host.draw(icon,{5,0,30,40},ctx,out);
    assert(out.images.back().style.opacity==.4f && out.images.back().style.clipRect.x==5);
    out.clear();
    assert(out.images.empty());
    ContextMenu menu;
    menu.addItem("Item",1).artwork=imageArtwork(image);
    menu.open({50,50},500,400);
    menu.draw(ctx,out);
    assert(out.images.size()==1 && out.images[0].style.layer==ImageLayer::Overlay);
    out.clear();
    ctx.windowActive=false;
    drawToolbarArtwork(ctx,out,imageArtwork(image),{0,0,16,16},.8f,0);
    assert(out.images.front().inactive==1 && out.images.front().style.opacity==.8f);
}

int main() { storage(); composition(); }
