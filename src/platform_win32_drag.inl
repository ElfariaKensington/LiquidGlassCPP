// Win32 OLE drag sources and destinations, shared by every Glass host window.
// This file is included inside the platform implementation's anonymous namespace.

constexpr UINT kBeginOleDrag = WM_APP + 0x253;
constexpr UINT_PTR kOleDragTick = 0x253;

DWORD toDropEffects(uint32_t operations) {
    DWORD result = DROPEFFECT_NONE;
    if (operations & DragOperation::Copy) result |= DROPEFFECT_COPY;
    if (operations & DragOperation::Move) result |= DROPEFFECT_MOVE;
    if (operations & DragOperation::Link) result |= DROPEFFECT_LINK;
    return result;
}
uint32_t fromDropEffects(DWORD effects) {
    uint32_t result = DragOperation::None;
    if (effects & DROPEFFECT_COPY) result |= DragOperation::Copy;
    if (effects & DROPEFFECT_MOVE) result |= DragOperation::Move;
    if (effects & DROPEFFECT_LINK) result |= DragOperation::Link;
    return result;
}
DWORD preferredDropEffect(DWORD allowed, DWORD keys) {
    if ((keys & (MK_CONTROL | MK_SHIFT)) == (MK_CONTROL | MK_SHIFT) && (allowed & DROPEFFECT_LINK)) return DROPEFFECT_LINK;
    if ((keys & MK_CONTROL) && (allowed & DROPEFFECT_COPY)) return DROPEFFECT_COPY;
    if ((keys & MK_SHIFT) && (allowed & DROPEFFECT_MOVE)) return DROPEFFECT_MOVE;
    if (allowed & DROPEFFECT_COPY) return DROPEFFECT_COPY;
    if (allowed & DROPEFFECT_MOVE) return DROPEFFECT_MOVE;
    return allowed & DROPEFFECT_LINK;
}

struct NativeDragFormat {
    CLIPFORMAT type = 0;
    std::vector<uint8_t> bytes;
};

static FORMATETC dragFormat(CLIPFORMAT type) {
    return FORMATETC{type, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
}
static CLIPFORMAT urlDragFormat() { return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"UniformResourceLocatorW")); }
static CLIPFORMAT htmlDragFormat() { return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"HTML Format")); }

static std::vector<uint8_t> copyDragGlobal(HGLOBAL memory) {
    if (!memory) return {};
    const SIZE_T size = GlobalSize(memory);
    if (!size || size > 32u * 1024u * 1024u) return {};
    const void* pointer = GlobalLock(memory);
    if (!pointer) return {};
    std::vector<uint8_t> bytes(size);
    std::memcpy(bytes.data(), pointer, size);
    GlobalUnlock(memory);
    return bytes;
}
static std::vector<uint8_t> getDragBytes(IDataObject* object, CLIPFORMAT type) {
    auto format = dragFormat(type);
    STGMEDIUM medium{};
    if (!object || FAILED(object->GetData(&format, &medium))) return {};
    auto bytes = medium.tymed == TYMED_HGLOBAL ? copyDragGlobal(medium.hGlobal) : std::vector<uint8_t>{};
    ReleaseStgMedium(&medium);
    return bytes;
}
static std::string decodeWideDrag(std::vector<uint8_t> bytes) {
    if (bytes.size() < sizeof(wchar_t)) return {};
    std::wstring wide(bytes.size() / sizeof(wchar_t), L'\0');
    std::memcpy(wide.data(), bytes.data(), wide.size() * sizeof(wchar_t));
    const auto end = wide.find(L'\0');
    if (end != std::wstring::npos) wide.resize(end);
    return wideToUtf8(wide.data(), static_cast<int>(wide.size()));
}
static size_t htmlOffset(const std::string& html, const char* key) {
    size_t start = html.find(key);
    if (start == std::string::npos) return std::string::npos;
    start += std::strlen(key);
    if (start >= html.size() || html[start] < '0' || html[start] > '9') return std::string::npos;
    size_t value = 0;
    while (start < html.size() && html[start] >= '0' && html[start] <= '9') {
        if (value > html.size()) return std::string::npos;
        value = value * 10 + (html[start++] - '0');
    }
    return value <= html.size() ? value : std::string::npos;
}
static DragData extractOleDrag(IDataObject* object) {
    DragData data;
    if (!object) return data;
    auto fileFormat = dragFormat(CF_HDROP);
    STGMEDIUM medium{};
    if (SUCCEEDED(object->GetData(&fileFormat, &medium))) {
        if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal) {
            HDROP files = reinterpret_cast<HDROP>(medium.hGlobal);
            const UINT count = std::min(DragQueryFileW(files, 0xffffffffu, nullptr, 0), 4096u);
            for (UINT i = 0; i < count; ++i) {
                const UINT length = DragQueryFileW(files, i, nullptr, 0);
                if (!length) continue;
                std::wstring path(length + 1, L'\0');
                if (DragQueryFileW(files, i, path.data(), length + 1))
                    data.filePaths.push_back(wideToUtf8(path.data(), static_cast<int>(length)));
            }
        }
        ReleaseStgMedium(&medium);
    }
    data.isFile = !data.filePaths.empty();
    data.url = decodeWideDrag(getDragBytes(object, urlDragFormat()));
    data.isLink = !data.url.empty();
    data.text = decodeWideDrag(getDragBytes(object, CF_UNICODETEXT));
    auto rawHtml = getDragBytes(object, htmlDragFormat());
    if (!rawHtml.empty()) {
        std::string html(rawHtml.begin(), rawHtml.end());
        const size_t first = htmlOffset(html, "StartFragment:");
        const size_t last = htmlOffset(html, "EndFragment:");
        if (first != std::string::npos && last != std::string::npos && first <= last)
            data.html = html.substr(first, last - first);
        const auto source = html.find("SourceURL:");
        if (source != std::string::npos) {
            const size_t end = html.find_first_of("\r\n", source + 10);
            data.htmlBaseUrl = html.substr(source + 10, end == std::string::npos ? std::string::npos : end - source - 10);
        }
    }
    data.isFragment = !data.text.empty() || !data.html.empty();
    return data;
}

class NativeDropTarget final : public IDropTarget {
    ULONG refs_ = 1;
    Win32Host& host_;
    DragData data_;
    DWORD offered_ = 0;
    DragEvent event(DWORD keys, POINTL point) const {
        POINT client{point.x, point.y};
        ScreenToClient(host_.hwnd, &client);
        DragEvent ev{};
        ev.x = client.x / host_.scale; ev.y = client.y / host_.scale;
        ev.allowedOps = fromDropEffects(offered_);
        ev.ctrl = (keys & MK_CONTROL) != 0; ev.shift = (keys & MK_SHIFT) != 0;
        ev.alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        return ev;
    }
public:
    explicit NativeDropTarget(Win32Host& host) : host_(host) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_IDropTarget) return E_NOINTERFACE;
        *out = static_cast<IDropTarget*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { auto count = --refs_; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* object, DWORD keys, POINTL point, DWORD* effect) override {
        if (!effect) return E_POINTER;
        offered_ = *effect;
        data_ = extractOleDrag(object);
        *effect = DROPEFFECT_NONE;
        if (host_.app && (data_.isFile || data_.isLink || data_.isFragment))
            *effect = preferredDropEffect(offered_ & toDropEffects(host_.app->onDragEntered(event(keys,point), data_)),keys);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD keys, POINTL point, DWORD* effect) override {
        if (!effect) return E_POINTER;
        *effect = DROPEFFECT_NONE;
        if (host_.app && (data_.isFile || data_.isLink || data_.isFragment))
            *effect = preferredDropEffect(offered_ & toDropEffects(host_.app->onDragUpdated(event(keys,point), data_)),keys);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (host_.app) host_.app->onDragExited();
        data_ = {}; offered_ = 0; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* object, DWORD keys, POINTL point, DWORD* effect) override {
        if (!effect) return E_POINTER;
        if (!offered_) offered_ = *effect;
        data_ = extractOleDrag(object);
        DWORD result = DROPEFFECT_NONE;
        if (host_.app && (data_.isFile || data_.isLink || data_.isFragment)) {
            auto ev = event(keys,point);
            result = preferredDropEffect(offered_ & toDropEffects(host_.app->onDragUpdated(ev, data_)),keys);
            if (!result || !host_.app->onDragPerformed(ev, data_)) {
                host_.app->onDragExited(); result = DROPEFFECT_NONE;
            }
        }
        *effect = result; data_ = {}; offered_ = 0; return S_OK;
    }
};

class NativeDataObject final : public IDataObject {
    ULONG refs_ = 1;
    std::vector<NativeDragFormat> formats_;
    const NativeDragFormat* lookup(const FORMATETC& format) const {
        if (format.dwAspect != DVASPECT_CONTENT || !(format.tymed & TYMED_HGLOBAL)) return nullptr;
        for (const auto& entry : formats_) if (entry.type == format.cfFormat) return &entry;
        return nullptr;
    }
    void add(CLIPFORMAT type, const void* pointer, size_t size) {
        if (!type || !pointer || !size) return;
        const auto* bytes = static_cast<const uint8_t*>(pointer);
        std::vector<uint8_t> copy(bytes, bytes + size);
        for (auto& entry : formats_) if (entry.type == type) { entry.bytes = std::move(copy); return; }
        formats_.push_back({type, std::move(copy)});
    }
    void addWide(CLIPFORMAT type, const std::string& text) {
        if (text.empty()) return;
        const auto wide = utf8ToWideClip(text);
        add(type, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
    }
public:
    explicit NativeDataObject(const DragData& data) {
        addWide(CF_UNICODETEXT, data.text.empty() ? data.url : data.text);
        addWide(urlDragFormat(), data.url);
        if (!data.filePaths.empty()) {
            std::wstring paths;
            for (const auto& file : data.filePaths) {
                if (file.empty()) continue;
                paths += utf8ToWideClip(file); paths.push_back(L'\0');
            }
            if (!paths.empty()) {
                paths.push_back(L'\0');
                DROPFILES drop{}; drop.pFiles = sizeof(drop); drop.fWide = TRUE;
                std::vector<uint8_t> bytes(sizeof(drop) + paths.size()*sizeof(wchar_t));
                std::memcpy(bytes.data(), &drop, sizeof(drop));
                std::memcpy(bytes.data()+sizeof(drop), paths.data(), paths.size()*sizeof(wchar_t));
                add(CF_HDROP, bytes.data(), bytes.size());
            }
        }
        if (!data.html.empty()) {
            const std::string prefix = "<html><body><!--StartFragment-->";
            const std::string suffix = "<!--EndFragment--></body></html>";
            const char* pattern = "Version:0.9\r\nStartHTML:%010zu\r\nEndHTML:%010zu\r\nStartFragment:%010zu\r\nEndFragment:%010zu\r\n";
            char header[160]{};
            const int headerSize = std::snprintf(header, sizeof(header), pattern, size_t(0), size_t(0), size_t(0), size_t(0));
            if (headerSize > 0 && size_t(headerSize) < sizeof(header)) {
                const size_t start = size_t(headerSize), fragment = start + prefix.size(), end = fragment + data.html.size();
                std::snprintf(header, sizeof(header), pattern, start, end + suffix.size(), fragment, end);
                const std::string html = std::string(header) + prefix + data.html + suffix;
                add(htmlDragFormat(), html.c_str(), html.size()+1);
            }
        }
    }
    bool empty() const { return formats_.empty(); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_IDataObject) return E_NOINTERFACE;
        *out = static_cast<IDataObject*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { auto count = --refs_; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format, STGMEDIUM* medium) override {
        if (!format || !medium) return E_POINTER;
        const auto* entry = lookup(*format);
        if (!entry) return DV_E_FORMATETC;
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, entry->bytes.size());
        if (!memory) return E_OUTOFMEMORY;
        auto* pointer = GlobalLock(memory);
        if (!pointer) { GlobalFree(memory); return E_OUTOFMEMORY; }
        std::memcpy(pointer, entry->bytes.data(), entry->bytes.size()); GlobalUnlock(memory);
        medium->tymed = TYMED_HGLOBAL; medium->hGlobal = memory; medium->pUnkForRelease = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return DATA_E_FORMATETC; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) override { return format && lookup(*format) ? S_OK : DV_E_FORMATETC; }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override {
        if (!out) return E_POINTER; out->ptd = nullptr; return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC* format, STGMEDIUM* medium, BOOL release) override {
        if (!format || !medium || medium->tymed != TYMED_HGLOBAL) return DV_E_TYMED;
        auto bytes = copyDragGlobal(medium->hGlobal);
        if (bytes.empty()) return DV_E_FORMATETC;
        add(format->cfFormat, bytes.data(), bytes.size());
        if (release) ReleaseStgMedium(medium);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction, IEnumFORMATETC** out) override {
        if (!out) return E_POINTER;
        if (direction != DATADIR_GET) { *out = nullptr; return E_NOTIMPL; }
        std::vector<FORMATETC> formats;
        for (const auto& entry : formats_) formats.push_back(dragFormat(entry.type));
        return SHCreateStdEnumFmtEtc(static_cast<UINT>(formats.size()), formats.data(), out);
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }
};

class NativeDropSource final : public IDropSource {
    ULONG refs_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_IDropSource) return E_NOINTERFACE;
        *out = static_cast<IDropSource*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { auto count = --refs_; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
        if (escape) return DRAGDROP_S_CANCEL;
        return (keys & (MK_LBUTTON | MK_RBUTTON)) ? S_OK : DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

static void configureNativeDragImage(IDataObject* data, const Image& image, Vec2 hotspot, float scale) {
    if (!image || image.width() <= 0 || image.height() <= 0) return;
    auto rgba = image.pixels();
    if (rgba.size() < size_t(image.width()) * image.height() * 4) return;
    IDragSourceHelper* helper = nullptr;
    if (FAILED(CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&helper)))) return;
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = image.width(); info.bmiHeader.biHeight = -image.height();
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (bitmap && pixels) {
        auto* bgra = static_cast<uint8_t*>(pixels);
        for (size_t i = 0; i < size_t(image.width()) * image.height() * 4; i += 4) {
            bgra[i] = rgba[i+2]; bgra[i+1] = rgba[i+1]; bgra[i+2] = rgba[i]; bgra[i+3] = rgba[i+3];
        }
        SHDRAGIMAGE drag{}; drag.sizeDragImage = {image.width(), image.height()};
        drag.ptOffset = {std::clamp(static_cast<LONG>(hotspot.x * scale), 0L, static_cast<LONG>(image.width()-1)),
                         std::clamp(static_cast<LONG>(hotspot.y * scale), 0L, static_cast<LONG>(image.height()-1))};
        drag.hbmpDragImage = bitmap; drag.crColorKey = static_cast<COLORREF>(0xffffffffu);
        if (FAILED(helper->InitializeFromBitmap(&drag, data))) DeleteObject(bitmap);
    } else if (bitmap) DeleteObject(bitmap);
    helper->Release();
}
