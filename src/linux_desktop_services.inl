// Linux desktop services use the session portal; callbacks are dispatched by
// the X11 host's GLib context on the UI thread. No toolkit-owned window loop.
#pragma once

namespace {
constexpr const char* portalName = "org.freedesktop.portal.Desktop";
constexpr const char* portalPath = "/org/freedesktop/portal/desktop";
constexpr const char* settingsInterface = "org.freedesktop.portal.Settings";
constexpr const char* chooserInterface = "org.freedesktop.portal.FileChooser";
constexpr const char* requestInterface = "org.freedesktop.portal.Request";

std::optional<bool> motionSetting(GVariant* value, bool kde = false) {
    if (!value) return {};
    GVariant* unwrapped = g_variant_ref(value);
    while (g_variant_is_of_type(unwrapped, G_VARIANT_TYPE_VARIANT)) {
        auto* child = g_variant_get_variant(unwrapped);
        g_variant_unref(unwrapped);
        unwrapped = child;
    }
    std::optional<bool> result;
    if (kde && g_variant_is_of_type(unwrapped, G_VARIANT_TYPE_DOUBLE))
        result = g_variant_get_double(unwrapped) <= 0;
    else if (!kde && g_variant_is_of_type(unwrapped, G_VARIANT_TYPE_UINT32))
        result = g_variant_get_uint32(unwrapped) == 1;
    g_variant_unref(unwrapped);
    return result;
}

std::optional<bool> readPortalMotion(GDBusConnection* bus, bool kde = false) {
    if (!bus) return {};
    const char* group = kde ? "org.kde.kdeglobals.KDE" : "org.freedesktop.appearance";
    const char* key = kde ? "AnimationDurationFactor" : "reduced-motion";
    GVariant* reply = g_dbus_connection_call_sync(bus, portalName, portalPath, settingsInterface, "Read",
        g_variant_new("(ss)",group,key), G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 650, nullptr, nullptr);
    if (!reply) return {};
    GVariant* value = g_variant_get_child_value(reply,0);
    auto result = motionSetting(value,kde);
    g_variant_unref(value);
    g_variant_unref(reply);
    return result;
}

GSettings* openDesktopSetting(const char* schema, const char* key) {
    auto* source = g_settings_schema_source_get_default();
    if (!source) return nullptr;
    auto* definition = g_settings_schema_source_lookup(source,schema,TRUE);
    if (!definition) return nullptr;
    GSettings* settings = g_settings_schema_has_key(definition,key) ? g_settings_new_full(definition,nullptr,nullptr) : nullptr;
    g_settings_schema_unref(definition);
    return settings;
}

bool usesGnomeSettings() {
    const char* value = std::getenv("XDG_CURRENT_DESKTOP");
    if (!value || !*value) return true;
    std::string desktop(value);
    std::transform(desktop.begin(),desktop.end(),desktop.begin(),[](unsigned char c) { return char(std::tolower(c)); });
    for (const char* name : {"gnome","unity","cosmic","cinnamon","pantheon"})
        if (desktop.find(name) != std::string::npos) return true;
    return false;
}

struct LinuxDesktopSettings {
    GDBusConnection* bus = nullptr;
    GSettings* accessibility = nullptr;
    GSettings* animations = nullptr;
    guint signal = 0;
    gulong accessibilitySignal = 0, animationsSignal = 0;
    std::optional<bool> portal, kde, fallback;

    void refreshFallback() {
        fallback.reset();
        if (accessibility) {
            GVariant* value = g_settings_get_value(accessibility,"reduced-motion");
            if (g_variant_is_of_type(value,G_VARIANT_TYPE_STRING))
                fallback = std::strcmp(g_variant_get_string(value,nullptr),"reduce")==0;
            else if (g_variant_is_of_type(value,G_VARIANT_TYPE_BOOLEAN)) fallback = bool(g_variant_get_boolean(value));
            g_variant_unref(value);
        }
        if (animations) fallback = fallback.value_or(false) || !g_settings_get_boolean(animations,"enable-animations");
    }

    LinuxDesktopSettings() {
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION,nullptr,nullptr);
        portal = readPortalMotion(bus);
        if (!portal) kde = readPortalMotion(bus,true);
        if (usesGnomeSettings()) {
            accessibility = openDesktopSetting("org.gnome.desktop.a11y.interface","reduced-motion");
            animations = openDesktopSetting("org.gnome.desktop.interface","enable-animations");
        }
        if (bus) signal = g_dbus_connection_signal_subscribe(bus,portalName,settingsInterface,"SettingChanged",portalPath,nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE, [](GDBusConnection*,const gchar*,const gchar*,const gchar*,const gchar*,GVariant* params,gpointer data) {
                auto& self = *static_cast<LinuxDesktopSettings*>(data);
                const gchar* group = nullptr; const gchar* key = nullptr; GVariant* value = nullptr;
                g_variant_get(params,"(&s&sv)",&group,&key,&value);
                if (std::strcmp(group,"org.freedesktop.appearance")==0 && std::strcmp(key,"reduced-motion")==0)
                    self.portal = motionSetting(value);
                else if (std::strcmp(group,"org.kde.kdeglobals.KDE")==0 && std::strcmp(key,"AnimationDurationFactor")==0)
                    self.kde = motionSetting(value,true);
                g_variant_unref(value);
            },this,nullptr);
        auto changed = +[](GSettings*,gchar*,gpointer data) { static_cast<LinuxDesktopSettings*>(data)->refreshFallback(); };
        if (accessibility) accessibilitySignal = g_signal_connect(accessibility,"changed::reduced-motion",G_CALLBACK(changed),this);
        if (animations) animationsSignal = g_signal_connect(animations,"changed::enable-animations",G_CALLBACK(changed),this);
        refreshFallback();
    }
    ~LinuxDesktopSettings() {
        if (signal) g_dbus_connection_signal_unsubscribe(bus,signal);
        if (accessibility) { if (accessibilitySignal) g_signal_handler_disconnect(accessibility,accessibilitySignal); g_object_unref(accessibility); }
        if (animations) { if (animationsSignal) g_signal_handler_disconnect(animations,animationsSignal); g_object_unref(animations); }
        if (bus) g_object_unref(bus);
    }
    LinuxDesktopSettings(const LinuxDesktopSettings&) = delete;
    SystemPreferences preferences() const {
        if (portal) return {portal};
        if (kde) return {kde};
        return {fallback};
    }
};

std::string extensionPattern(const std::string& extension) {
    std::string glob = "*.";
    for (unsigned char c : extension) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            glob += '[';
            glob += char(std::tolower(c));
            glob += char(std::toupper(c));
            glob += ']';
        } else glob += char(c);
    }
    return glob;
}

class PortalFileDialog : public std::enable_shared_from_this<PortalFileDialog> {
    GDBusConnection* bus_ = nullptr;
    guint subscription_ = 0;
    std::string requestPath_;
    FileDialogCompletion completion_;
    bool finished_ = false;
    FileDialogMode mode_ = FileDialogMode::OpenFiles;
    bool multiple_ = false;

    using Hold = std::shared_ptr<PortalFileDialog>;
    void closeRequest(const std::string& path) {
        if (bus_ && !path.empty()) g_dbus_connection_call(bus_,portalName,path.c_str(),requestInterface,"Close",
            nullptr,nullptr,G_DBUS_CALL_FLAGS_NONE,1000,nullptr,nullptr,nullptr);
    }
    void finish(FileDialogResult result) {
        if (finished_) return;
        finished_ = true;
        if (subscription_) {
            guint id = std::exchange(subscription_,0);
            g_dbus_connection_signal_unsubscribe(bus_,id);
        }
        auto completion = std::exchange(completion_,{});
        if (completion) completion(std::move(result));
    }
    FileDialogResult responseResult(GVariant* params) const {
        guint32 response = 2; GVariant* data = nullptr;
        g_variant_get(params,"(u@a{sv})",&response,&data);
        FileDialogResult result{response == 0 ? FileDialogStatus::Accepted : response == 1 ? FileDialogStatus::Cancelled : FileDialogStatus::Failed, {}, {}};
        if (response == 0) {
            GVariant* uris = g_variant_lookup_value(data,"uris",G_VARIANT_TYPE_STRING_ARRAY);
            if (uris) {
                GVariantIter it; const gchar* uri = nullptr;
                g_variant_iter_init(&it,uris);
                while (g_variant_iter_next(&it,"&s",&uri)) {
                    gchar* path = g_filename_from_uri(uri,nullptr,nullptr);
                    gchar* utf8 = path ? g_filename_to_utf8(path,-1,nullptr,nullptr,nullptr) : nullptr;
                    if (utf8 && (mode_ != FileDialogMode::OpenFolders || g_file_test(path,G_FILE_TEST_IS_DIR))) result.paths.emplace_back(utf8);
                    else result.status = FileDialogStatus::Failed;
                    g_free(utf8); g_free(path);
                }
                g_variant_unref(uris);
            }
            if (result.paths.empty() || (!multiple_ && result.paths.size() != 1) || result.status == FileDialogStatus::Failed) {
                result.status = FileDialogStatus::Failed;
                result.paths.clear();
                result.message = "The portal did not return local filesystem paths";
            }
        }
        g_variant_unref(data);
        return result;
    }
    void subscribe(const std::string& path) {
        if (subscription_) g_dbus_connection_signal_unsubscribe(bus_,subscription_);
        subscription_ = g_dbus_connection_signal_subscribe(bus_,portalName,requestInterface,"Response",path.c_str(),nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE, [](GDBusConnection*,const gchar*,const gchar*,const gchar*,const gchar*,GVariant* params,gpointer data) {
                auto self = *static_cast<Hold*>(data);
                self->finish(self->responseResult(params));
            },new Hold(shared_from_this()),[](gpointer data) { delete static_cast<Hold*>(data); });
    }
public:
    explicit PortalFileDialog(GDBusConnection* bus, FileDialogCompletion completion)
        : bus_(bus ? G_DBUS_CONNECTION(g_object_ref(bus)) : nullptr), completion_(std::move(completion)) {}
    ~PortalFileDialog() { if (bus_) g_object_unref(bus_); }
    bool finished() const { return finished_; }
    void cancel() {
        if (finished_) return;
        closeRequest(requestPath_);
        finish({FileDialogStatus::Cancelled,{}, {}});
    }
    void start(Window parent, const FileDialogOptions& options) {
        mode_ = options.mode;
        multiple_ = options.multiple;
        if (options.mode == FileDialogMode::OpenFilesAndFolders) {
            g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer data) -> gboolean {
                auto self = *static_cast<Hold*>(data);
                self->finish({FileDialogStatus::Unavailable, {},
                              "XDG Desktop Portal file chooser cannot combine file and folder selection"});
                return G_SOURCE_REMOVE;
            }, new Hold(shared_from_this()), [](gpointer data) { delete static_cast<Hold*>(data); });
            return;
        }
        if (!bus_) {
            g_idle_add_full(G_PRIORITY_DEFAULT,[](gpointer data) -> gboolean {
                auto self = *static_cast<Hold*>(data);
                self->finish({FileDialogStatus::Unavailable,{},"The desktop session bus is unavailable"});
                return G_SOURCE_REMOVE;
            },new Hold(shared_from_this()),[](gpointer data) { delete static_cast<Hold*>(data); });
            return;
        }
        static unsigned long tokenCounter = 0;
        std::string token = "lg_file_" + std::to_string(++tokenCounter);
        const char* uniqueName = g_dbus_connection_get_unique_name(bus_);
        std::string sender = uniqueName && *uniqueName == ':' ? uniqueName+1 : "";
        std::replace(sender.begin(),sender.end(),'.','_');
        requestPath_ = std::string(portalPath)+"/request/"+sender+"/"+token;
        subscribe(requestPath_);
        GVariantBuilder opts;
        g_variant_builder_init(&opts,G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&opts,"{sv}","handle_token",g_variant_new_string(token.c_str()));
        if (!options.acceptLabel.empty()) g_variant_builder_add(&opts,"{sv}","accept_label",g_variant_new_string(options.acceptLabel.c_str()));
        g_variant_builder_add(&opts,"{sv}","modal",g_variant_new_boolean(TRUE));
        bool save = options.mode == FileDialogMode::SaveFile;
        if (!save) {
            g_variant_builder_add(&opts,"{sv}","multiple",g_variant_new_boolean(options.multiple));
            if (options.mode == FileDialogMode::OpenFolders)
                g_variant_builder_add(&opts,"{sv}","directory",g_variant_new_boolean(TRUE));
        } else if (!options.suggestedName.empty()) {
            g_variant_builder_add(&opts,"{sv}","current_name",g_variant_new_string(options.suggestedName.c_str()));
        }
        if (!options.initialDirectory.empty()) {
            gchar* path = g_filename_from_utf8(options.initialDirectory.c_str(),-1,nullptr,nullptr,nullptr);
            if (path) { g_variant_builder_add(&opts,"{sv}","current_folder",g_variant_new_bytestring(path)); g_free(path); }
        }
        if (options.mode != FileDialogMode::OpenFolders && !options.filters.empty()) {
            GVariantBuilder filters; g_variant_builder_init(&filters,G_VARIANT_TYPE("a(sa(us))"));
            for (const auto& filter : options.filters) {
                GVariantBuilder rules; g_variant_builder_init(&rules,G_VARIANT_TYPE("a(us)"));
                for (const auto& extension : filter.extensions)
                    if (!extension.empty()) g_variant_builder_add(&rules,"(us)",0u,extensionPattern(extension).c_str());
                g_variant_builder_add(&filters,"(s@a(us))",filter.label.c_str(),g_variant_builder_end(&rules));
            }
            g_variant_builder_add(&opts,"{sv}","filters",g_variant_builder_end(&filters));
        }
        char parentId[64]; std::snprintf(parentId,sizeof(parentId),"x11:%lx",parent);
        g_dbus_connection_call(bus_,portalName,portalPath,chooserInterface,save ? "SaveFile" : "OpenFile",
            g_variant_new("(ss@a{sv})",parentId,options.title.c_str(),g_variant_builder_end(&opts)),G_VARIANT_TYPE("(o)"),
            G_DBUS_CALL_FLAGS_NONE,5000,nullptr,[](GObject* object,GAsyncResult* result,gpointer data) {
                std::unique_ptr<Hold> hold(static_cast<Hold*>(data)); auto self = *hold;
                GError* error = nullptr;
                GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(object),result,&error);
                if (!reply) {
                    bool unavailable = error && (g_error_matches(error,G_DBUS_ERROR,G_DBUS_ERROR_SERVICE_UNKNOWN) ||
                        g_error_matches(error,G_DBUS_ERROR,G_DBUS_ERROR_UNKNOWN_METHOD) ||
                        g_error_matches(error,G_DBUS_ERROR,G_DBUS_ERROR_NAME_HAS_NO_OWNER));
                    self->finish({unavailable ? FileDialogStatus::Unavailable : FileDialogStatus::Failed,{},error ? error->message : "File chooser request failed"});
                    if (error) g_error_free(error);
                    return;
                }
                const gchar* path = nullptr; g_variant_get(reply,"(&o)",&path);
                if (self->finished_) self->closeRequest(path);
                else if (self->requestPath_ != path) {
                    self->requestPath_ = path;
                    self->subscribe(self->requestPath_);
                }
                g_variant_unref(reply);
            },new Hold(shared_from_this()));
    }
};

class LinuxNotificationService {
    GDBusConnection* bus_ = nullptr;
    guint actionSub_ = 0;
    guint closedSub_ = 0;
    uint64_t nextId_ = 0;
    std::map<uint32_t, std::string> idByServer_;
    std::map<std::string, uint32_t> serverById_;
    ForegroundNotificationPolicy policy_{};
    std::function<void(DesktopNotificationActivation)> onActivate_;

    void ensureBus() {
        if (bus_) return;
        GError* err = nullptr;
        bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
        if (err) g_error_free(err);
        if (!bus_) return;
        actionSub_ = g_dbus_connection_signal_subscribe(
            bus_, "org.freedesktop.Notifications", "org.freedesktop.Notifications",
            "ActionInvoked", "/org/freedesktop/Notifications", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*,
               GVariant* params, gpointer data) {
                auto* self = static_cast<LinuxNotificationService*>(data);
                uint32_t serverId = 0;
                const gchar* actionKey = nullptr;
                g_variant_get(params, "(u&s)", &serverId, &actionKey);
                auto it = self->idByServer_.find(serverId);
                if (it != self->idByServer_.end() && self->onActivate_) {
                    auto cb = self->onActivate_;
                    cb({it->second, actionKey ? actionKey : "default"});
                }
            }, this, nullptr);
        closedSub_ = g_dbus_connection_signal_subscribe(
            bus_, "org.freedesktop.Notifications", "org.freedesktop.Notifications",
            "NotificationClosed", "/org/freedesktop/Notifications", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*,
               GVariant* params, gpointer data) {
                auto* self = static_cast<LinuxNotificationService*>(data);
                uint32_t serverId = 0, reason = 0;
                g_variant_get(params, "(uu)", &serverId, &reason);
                auto it = self->idByServer_.find(serverId);
                if (it != self->idByServer_.end()) {
                    self->serverById_.erase(it->second);
                    self->idByServer_.erase(it);
                }
            }, this, nullptr);
    }

public:
    ~LinuxNotificationService() {
        if (bus_ && actionSub_) g_dbus_connection_signal_unsubscribe(bus_, actionSub_);
        if (bus_ && closedSub_) g_dbus_connection_signal_unsubscribe(bus_, closedSub_);
        if (bus_) g_object_unref(bus_);
    }

    NotificationCapabilities capabilities() {
        ensureBus();
        bool ok = bus_ != nullptr;
        return {ok, false, false, ok, false};
    }

    void queryPermission(std::function<void(NotificationPermission, std::string)> cb) {
        if (!cb) return;
        ensureBus();
        if (bus_) cb(NotificationPermission::Authorized, {});
        else cb(NotificationPermission::Unavailable, "The desktop session bus is unavailable");
    }

    void setPolicy(ForegroundNotificationPolicy p) { policy_ = p; }
    void setActivationCallback(std::function<void(DesktopNotificationActivation)> cb) {
        onActivate_ = std::move(cb);
        ensureBus();
    }

    void post(DesktopNotificationRequest request, std::function<void(DesktopNotificationResult)> completion) {
        ensureBus();
        std::string finalId = request.id.empty() ? ("lg-linux-" + std::to_string(++nextId_)) : request.id;
        if (!bus_) {
            if (completion) completion({NotificationPostStatus::Unavailable, finalId, "The desktop session bus is unavailable"});
            return;
        }
        uint32_t replacesId = 0;
        if (auto it = serverById_.find(finalId); it != serverById_.end()) replacesId = it->second;
        std::string body = request.subtitle.empty() ? request.body : (request.subtitle + "\n" + request.body);
        GVariantBuilder actions;
        g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
        g_variant_builder_add(&actions, "s", "default");
        g_variant_builder_add(&actions, "s", "Open");
        GVariantBuilder hints;
        g_variant_builder_init(&hints, G_VARIANT_TYPE_VARDICT);
        if (!request.playSound) {
            g_variant_builder_add(&hints, "{sv}", "suppress-sound", g_variant_new_boolean(TRUE));
        }
        struct CallCtx {
            LinuxNotificationService* self;
            std::string id;
            std::function<void(DesktopNotificationResult)> cb;
        };
        auto* ctx = new CallCtx{this, finalId, std::move(completion)};
        g_dbus_connection_call(
            bus_, "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
            "org.freedesktop.Notifications", "Notify",
            g_variant_new("(susss@as@a{sv}i)", "LiquidGlass", replacesId, "",
                          request.title.c_str(), body.c_str(),
                          g_variant_builder_end(&actions), g_variant_builder_end(&hints), -1),
            G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr,
            [](GObject* obj, GAsyncResult* res, gpointer data) {
                std::unique_ptr<CallCtx> ctx(static_cast<CallCtx*>(data));
                GError* err = nullptr;
                GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(obj), res, &err);
                if (!reply) {
                    bool unavailable = err && (g_error_matches(err, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
                        g_error_matches(err, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER));
                    if (ctx->cb) {
                        ctx->cb({unavailable ? NotificationPostStatus::Unavailable : NotificationPostStatus::Failed,
                                 ctx->id, err ? err->message : "Notification call failed"});
                    }
                    if (err) g_error_free(err);
                    return;
                }
                uint32_t serverId = 0;
                g_variant_get(reply, "(u)", &serverId);
                g_variant_unref(reply);
                ctx->self->idByServer_[serverId] = ctx->id;
                ctx->self->serverById_[ctx->id] = serverId;
                if (ctx->cb) ctx->cb({NotificationPostStatus::Posted, ctx->id, {}});
            }, ctx);
    }

    void remove(const std::string& id) {
        if (!bus_ || id.empty()) return;
        auto it = serverById_.find(id);
        if (it == serverById_.end()) return;
        uint32_t serverId = it->second;
        serverById_.erase(it);
        idByServer_.erase(serverId);
        g_dbus_connection_call(
            bus_, "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
            "org.freedesktop.Notifications", "CloseNotification",
            g_variant_new("(u)", serverId), nullptr, G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, nullptr, nullptr);
    }
};

class LinuxDeviceAuthRequest : public std::enable_shared_from_this<LinuxDeviceAuthRequest> {
    GDBusConnection* bus_ = nullptr;
    std::string cancelId_;
    DeviceAuthCompletion completion_;
    bool finished_ = false;

    void finish(DeviceAuthResult res) {
        if (finished_) return;
        finished_ = true;
        auto cb = std::exchange(completion_, {});
        if (cb) cb(std::move(res));
    }

public:
    LinuxDeviceAuthRequest(GDBusConnection* bus, DeviceAuthCompletion completion)
        : bus_(bus), completion_(std::move(completion)) {
        if (bus_) g_object_ref(bus_);
    }
    ~LinuxDeviceAuthRequest() {
        if (bus_) g_object_unref(bus_);
    }
    bool finished() const { return finished_; }

    void cancel() {
        if (finished_) return;
        if (bus_ && !cancelId_.empty()) {
            g_dbus_connection_call(
                bus_, "org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority",
                "org.freedesktop.PolicyKit1.Authority", "CancelCheckAuthorization",
                g_variant_new("(s)", cancelId_.c_str()), nullptr, G_DBUS_CALL_FLAGS_NONE, 2000,
                nullptr, nullptr, nullptr);
        }
        finish({DeviceAuthStatus::Cancelled, {}});
    }

    void start(const DeviceAuthRequest& req) {
        using Hold = std::shared_ptr<LinuxDeviceAuthRequest>;
        if (!bus_) {
            g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer data) -> gboolean {
                auto self = *static_cast<Hold*>(data);
                self->finish({DeviceAuthStatus::Unavailable, "System D-Bus / PolicyKit is unavailable"});
                return G_SOURCE_REMOVE;
            }, new Hold(shared_from_this()), [](gpointer data) { delete static_cast<Hold*>(data); });
            return;
        }
        static uint64_t counter = 0;
        cancelId_ = "lg-auth-" + std::to_string(++counter);
        GVariantBuilder subjectDetails;
        g_variant_builder_init(&subjectDetails, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&subjectDetails, "{sv}", "pid", g_variant_new_uint32((uint32_t)getpid()));
        g_variant_builder_add(&subjectDetails, "{sv}", "start-time", g_variant_new_uint64(0));
        GVariantBuilder details;
        g_variant_builder_init(&details, G_VARIANT_TYPE("a{ss}"));
        if (!req.reason.empty()) {
            g_variant_builder_add(&details, "{ss}", "polkit.message", req.reason.c_str());
        }
        g_dbus_connection_call(
            bus_, "org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority",
            "org.freedesktop.PolicyKit1.Authority", "CheckAuthorization",
            g_variant_new("((s@a{sv})s@a{ss}us)",
                          "unix-process", g_variant_builder_end(&subjectDetails),
                          "org.freedesktop.policykit.exec",
                          g_variant_builder_end(&details),
                          1u, // AllowUserInteraction
                          cancelId_.c_str()),
            G_VARIANT_TYPE("((bba{ss}))"), G_DBUS_CALL_FLAGS_NONE, 60000, nullptr,
            [](GObject* obj, GAsyncResult* res, gpointer data) {
                std::unique_ptr<Hold> hold(static_cast<Hold*>(data));
                auto self = *hold;
                GError* err = nullptr;
                GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(obj), res, &err);
                if (!reply) {
                    bool unavail = err && (g_error_matches(err, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
                        g_error_matches(err, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER));
                    self->finish({unavail ? DeviceAuthStatus::Unavailable : DeviceAuthStatus::Failed,
                                  err ? err->message : "PolicyKit authorization failed"});
                    if (err) g_error_free(err);
                    return;
                }
                gboolean isAuthorized = FALSE, isChallenge = FALSE;
                GVariant* outDetails = nullptr;
                g_variant_get(reply, "((bb@a{ss}))", &isAuthorized, &isChallenge, &outDetails);
                bool dismissed = false;
                if (outDetails) {
                    const gchar* val = nullptr;
                    if (g_variant_lookup(outDetails, "polkit.dismissed", "&s", &val) && val && std::strcmp(val, "true") == 0) {
                        dismissed = true;
                    }
                    g_variant_unref(outDetails);
                }
                g_variant_unref(reply);
                if (isAuthorized) self->finish({DeviceAuthStatus::Matched, {}});
                else if (dismissed) self->finish({DeviceAuthStatus::Cancelled, {}});
                else self->finish({DeviceAuthStatus::Failed, "Authentication was not authorized"});
            }, new Hold(shared_from_this()));
    }
};

static GDBusConnection* linuxSystemBus() {
    static GDBusConnection* bus = []() -> GDBusConnection* {
        GError* err = nullptr;
        auto* conn = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err);
        if (err) g_error_free(err);
        return conn;
    }();
    return bus;
}

static bool linuxBusHasOwner(GDBusConnection* bus, const char* busName) {
    if (!bus || !busName) return false;
    GError* err = nullptr;
    GVariant* reply = g_dbus_connection_call_sync(
        bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "NameHasOwner", g_variant_new("(s)", busName),
        G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE, 150, nullptr, &err);
    if (err) g_error_free(err);
    if (!reply) return false;
    gboolean owned = FALSE;
    g_variant_get(reply, "(b)", &owned);
    g_variant_unref(reply);
    return owned == TRUE;
}

// Linux Global Menu (Option 3): exports AppMenuBar over com.canonical.dbusmenu
// and registers each X11 window with com.canonical.AppMenu.Registrar (KDE/XFCE/Budgie).
class LinuxGlobalMenuExporter {
    static constexpr const char* kDbusMenuXml = R"(
<node>
  <interface name='com.canonical.dbusmenu'>
    <property name='Version' type='u' access='read'/>
    <property name='Status' type='s' access='read'/>
    <method name='GetLayout'>
      <arg type='i' name='parentId' direction='in'/>
      <arg type='i' name='recursionDepth' direction='in'/>
      <arg type='as' name='propertyNames' direction='in'/>
      <arg type='u' name='revision' direction='out'/>
      <arg type='(ia{sv}av)' name='layout' direction='out'/>
    </method>
    <method name='GetGroupProperties'>
      <arg type='ai' name='ids' direction='in'/>
      <arg type='as' name='propertyNames' direction='in'/>
      <arg type='a(ia{sv})' name='properties' direction='out'/>
    </method>
    <method name='Event'>
      <arg type='i' name='id' direction='in'/>
      <arg type='s' name='eventId' direction='in'/>
      <arg type='v' name='data' direction='in'/>
      <arg type='u' name='timestamp' direction='in'/>
    </method>
    <method name='AboutToShow'>
      <arg type='i' name='id' direction='in'/>
      <arg type='b' name='needUpdate' direction='out'/>
    </method>
    <signal name='LayoutUpdated'>
      <arg type='u' name='revision'/>
      <arg type='i' name='parent'/>
    </signal>
  </interface>
</node>
)";

    struct NodeEntry {
        int32_t id = 0;
        bool isTopMenu = false;
        size_t topIndex = 0;
        AppMenuItem* itemPtr = nullptr; // Points into menuBar_ storage
        std::vector<int32_t> children;
    };

    GDBusConnection* bus_ = nullptr;
    GDBusNodeInfo* introspect_ = nullptr;
    Window x11Window_ = 0;
    std::string objectPath_;
    guint regId_ = 0;
    uint32_t revision_ = 1;
    AppMenuBar menuBar_;
    std::map<int32_t, NodeEntry> nodes_;

    void indexItems(std::vector<AppMenuItem>& items, int32_t parentId, int32_t& nextId) {
        for (auto& item : items) {
            int32_t id = nextId++;
            NodeEntry entry;
            entry.id = id;
            entry.itemPtr = &item;
            nodes_[parentId].children.push_back(id);
            nodes_[id] = std::move(entry);
            if (!item.submenu.empty()) {
                indexItems(item.submenu, id, nextId);
            }
        }
    }

    void rebuildIndex() {
        nodes_.clear();
        NodeEntry root;
        root.id = 0;
        nodes_[0] = std::move(root);
        int32_t nextId = 1;
        for (size_t i = 0; i < menuBar_.menus.size(); ++i) {
            int32_t id = nextId++;
            NodeEntry top;
            top.id = id;
            top.isTopMenu = true;
            top.topIndex = i;
            nodes_[0].children.push_back(id);
            nodes_[id] = std::move(top);
            indexItems(menuBar_.menus[i].items, id, nextId);
        }
    }

    GVariant* buildProperties(int32_t id) {
        GVariantBuilder props;
        g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
        auto it = nodes_.find(id);
        if (id == 0 || it == nodes_.end()) {
            g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
            return g_variant_builder_end(&props);
        }
        const auto& node = it->second;
        if (node.isTopMenu && node.topIndex < menuBar_.menus.size()) {
            const auto& top = menuBar_.menus[node.topIndex];
            g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(top.title.c_str()));
            g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(TRUE));
            g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));
            g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
            return g_variant_builder_end(&props);
        }
        if (node.itemPtr) {
            const auto& item = *node.itemPtr;
            if (item.separator) {
                g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
                return g_variant_builder_end(&props);
            }
            AppMenuItemState st;
            st.title = item.title;
            st.enabled = item.enabled;
            st.checked = item.checked;
            st.mixed = item.mixed;
            st.hidden = item.hidden;
            if (item.onValidate) {
                auto cb = item.onValidate;
                cb(st);
            }
            g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(st.title.c_str()));
            g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(st.enabled ? TRUE : FALSE));
            g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(st.hidden ? FALSE : TRUE));
            if (st.checked || st.mixed) {
                g_variant_builder_add(&props, "{sv}", "toggle-type", g_variant_new_string("checkmark"));
                g_variant_builder_add(&props, "{sv}", "toggle-state", g_variant_new_int32(st.mixed ? -1 : 1));
            }
            if (!item.submenu.empty() || item.onWillOpen) {
                g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
            }
            if (!item.shortcut.key.empty()) {
                GVariantBuilder outer;
                g_variant_builder_init(&outer, G_VARIANT_TYPE("aas"));
                GVariantBuilder chord;
                g_variant_builder_init(&chord, G_VARIANT_TYPE("as"));
                if (item.shortcut.ctrl || item.shortcut.primary || item.shortcut.cmd)
                    g_variant_builder_add(&chord, "s", "Control");
                if (item.shortcut.alt) g_variant_builder_add(&chord, "s", "Alt");
                if (item.shortcut.shift) g_variant_builder_add(&chord, "s", "Shift");
                g_variant_builder_add(&chord, "s", item.shortcut.key.c_str());
                g_variant_builder_add(&outer, "@as", g_variant_builder_end(&chord));
                g_variant_builder_add(&props, "{sv}", "shortcut", g_variant_builder_end(&outer));
            }
        }
        return g_variant_builder_end(&props);
    }

    GVariant* buildLayoutNode(int32_t id, int32_t depth) {
        GVariant* props = buildProperties(id);
        GVariantBuilder children;
        g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
        if (depth != 0) {
            auto it = nodes_.find(id);
            if (it != nodes_.end()) {
                int32_t nextDepth = depth > 0 ? (depth - 1) : -1;
                for (int32_t cid : it->second.children) {
                    g_variant_builder_add(&children, "v", buildLayoutNode(cid, nextDepth));
                }
            }
        }
        return g_variant_new("(i@a{sv}@av)", id, props, g_variant_builder_end(&children));
    }

    static void handleMethodCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                 const gchar* methodName, GVariant* params,
                                 GDBusMethodInvocation* invocation, gpointer userData) {
        auto* self = static_cast<LinuxGlobalMenuExporter*>(userData);
        if (std::strcmp(methodName, "GetLayout") == 0) {
            int32_t parentId = 0, depth = -1;
            g_variant_get(params, "(ii@as)", &parentId, &depth, nullptr);
            GVariant* layout = self->buildLayoutNode(parentId, depth);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(u@(ia{sv}av))", self->revision_, layout));
        } else if (std::strcmp(methodName, "GetGroupProperties") == 0) {
            GVariantIter* iter = nullptr;
            g_variant_get(params, "(ai@as)", &iter, nullptr);
            GVariantBuilder out;
            g_variant_builder_init(&out, G_VARIANT_TYPE("a(ia{sv})"));
            int32_t id = 0;
            while (iter && g_variant_iter_next(iter, "i", &id)) {
                g_variant_builder_add(&out, "(i@a{sv})", id, self->buildProperties(id));
            }
            if (iter) g_variant_iter_free(iter);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(@a(ia{sv}))", g_variant_builder_end(&out)));
        } else if (std::strcmp(methodName, "AboutToShow") == 0) {
            int32_t id = 0;
            g_variant_get(params, "(i)", &id);
            bool updated = false;
            auto it = self->nodes_.find(id);
            if (it != self->nodes_.end()) {
                if (it->second.isTopMenu && it->second.topIndex < self->menuBar_.menus.size()) {
                    auto& top = self->menuBar_.menus[it->second.topIndex];
                    if (top.onWillOpen) {
                        auto cb = top.onWillOpen;
                        cb(top.items);
                        updated = true;
                    }
                } else if (it->second.itemPtr && it->second.itemPtr->onWillOpen) {
                    auto cb = it->second.itemPtr->onWillOpen;
                    cb(it->second.itemPtr->submenu);
                    updated = true;
                }
            }
            if (updated) {
                ++self->revision_;
                self->rebuildIndex();
            }
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", updated ? TRUE : FALSE));
        } else if (std::strcmp(methodName, "Event") == 0) {
            int32_t id = 0;
            const gchar* evId = nullptr;
            g_variant_get(params, "(i&svu)", &id, &evId, nullptr, nullptr);
            if (evId && std::strcmp(evId, "clicked") == 0) {
                auto it = self->nodes_.find(id);
                if (it != self->nodes_.end() && it->second.itemPtr && it->second.itemPtr->onAction) {
                    auto action = it->second.itemPtr->onAction;
                    action();
                }
            }
            g_dbus_method_invocation_return_value(invocation, nullptr);
        } else {
            g_dbus_method_invocation_return_dbus_error(invocation, "org.freedesktop.DBus.Error.UnknownMethod", methodName);
        }
    }

    static GVariant* handleGetProperty(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                       const gchar* propName, GError**, gpointer) {
        if (std::strcmp(propName, "Version") == 0) return g_variant_new_uint32(3u);
        if (std::strcmp(propName, "Status") == 0) return g_variant_new_string("normal");
        return nullptr;
    }

public:
    static bool queryRegistrarActive(GDBusConnection* bus) {
        if (!bus) return false;
        GError* err = nullptr;
        GVariant* reply = g_dbus_connection_call_sync(
            bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
            "NameHasOwner", g_variant_new("(s)", "com.canonical.AppMenu.Registrar"),
            G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE, 150, nullptr, &err);
        if (err) g_error_free(err);
        if (!reply) return false;
        gboolean owned = FALSE;
        g_variant_get(reply, "(b)", &owned);
        g_variant_unref(reply);
        return owned == TRUE;
    }

    LinuxGlobalMenuExporter(GDBusConnection* bus, Display* dpy, Window win)
        : bus_(bus), x11Window_(win) {
        if (!bus_ || !win) return;
        g_object_ref(bus_);
        objectPath_ = "/org/liquidglass/MenuBar/" + std::to_string((unsigned long)win);
        GError* err = nullptr;
        introspect_ = g_dbus_node_info_new_for_xml(kDbusMenuXml, &err);
        if (err) { g_error_free(err); err = nullptr; }
        if (!introspect_ || !introspect_->interfaces || !introspect_->interfaces[0]) return;

        static const GDBusInterfaceVTable vtable = {handleMethodCall, handleGetProperty, nullptr, {nullptr}};
        regId_ = g_dbus_connection_register_object(
            bus_, objectPath_.c_str(), introspect_->interfaces[0], &vtable, this, nullptr, &err);
        if (err) { g_error_free(err); err = nullptr; }
        if (!regId_) return;

        // Advertise service & object path on the X11 window for KDE / XFCE / Budgie panels
        const char* uniqueName = g_dbus_connection_get_unique_name(bus_);
        if (dpy && uniqueName) {
            Atom aService = XInternAtom(dpy, "_KDE_NET_WM_APPMENU_SERVICE_NAME", False);
            Atom aPath = XInternAtom(dpy, "_KDE_NET_WM_APPMENU_OBJECT_PATH", False);
            XChangeProperty(dpy, win, aService, XA_STRING, 8, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(uniqueName), (int)std::strlen(uniqueName));
            XChangeProperty(dpy, win, aPath, XA_STRING, 8, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(objectPath_.c_str()), (int)objectPath_.size());
        }
        g_dbus_connection_call(
            bus_, "com.canonical.AppMenu.Registrar", "/com/canonical/AppMenu/Registrar",
            "com.canonical.AppMenu.Registrar", "RegisterWindow",
            g_variant_new("(uo)", (uint32_t)win, objectPath_.c_str()),
            nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr, nullptr);
    }

    ~LinuxGlobalMenuExporter() {
        if (bus_ && regId_) {
            g_dbus_connection_call(
                bus_, "com.canonical.AppMenu.Registrar", "/com/canonical/AppMenu/Registrar",
                "com.canonical.AppMenu.Registrar", "UnregisterWindow",
                g_variant_new("(u)", (uint32_t)x11Window_),
                nullptr, G_DBUS_CALL_FLAGS_NONE, 500, nullptr, nullptr, nullptr);
            g_dbus_connection_unregister_object(bus_, regId_);
        }
        if (introspect_) g_dbus_node_info_unref(introspect_);
        if (bus_) g_object_unref(bus_);
    }

    void setMenuBar(const AppMenuBar& bar) {
        menuBar_ = bar;
        ++revision_;
        rebuildIndex();
        if (bus_ && regId_) {
            g_dbus_connection_emit_signal(
                bus_, nullptr, objectPath_.c_str(), "com.canonical.dbusmenu", "LayoutUpdated",
                g_variant_new("(ui)", revision_, 0), nullptr);
        }
    }
};

} // namespace
