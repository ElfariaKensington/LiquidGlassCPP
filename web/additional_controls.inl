// DOM adapters for the retained desktop editors and portable iOS presentations.
// This file shares the binding registry in elements.cpp.

struct WebArea : TextArea { Rect bounds() const { return frame; } };

struct WebMenu : ios::NavigationBar {
    int controlId = -1;
    bool expanded = false;
    void draw(const ElementContext& c, DrawList& out, Renderer* renderer) {
        ios::NavigationBar::draw(c,out,renderer);
        // The anchor remains occupied until the closing bridge has dissolved.
        if (expanded != morphingMenu.isActive()) {
            expanded = morphingMenu.isActive();
            emit(controlId,"expanded",expanded);
        }
    }
};

struct WebPush : PushButton {
    void focus() {}
    bool input(const InputEvent& event) {
        if (event.type == InputEvent::KeyDown && state().enabled &&
            (event.ch == ' ' || event.keyCode == KeyCode::Return)) {
            if (onClick) onClick();
            return true;
        }
        return PushButton::input(event);
    }
};
struct WebRadio : WebCheckbox {
    void draw(const ElementContext& c, DrawList& out) {
        drawRadioButton(c,out,themeFor(c),frame.x,frame.center().y-config.size/2,
                        checked(),label,{},&config,state());
    }
};
struct WebPopup : PopUpButton {
    int controlId = -1;
    bool expanded = false;
    bool isModal() const { return isOpen(); }
    void draw(const ElementContext& c, DrawList& out, Renderer* renderer = nullptr) {
        PopUpButton::draw(c, out, renderer);
        if (expanded != isOpen()) {
            expanded = isOpen();
            emit(controlId, "expanded", expanded);
        }
    }
    std::string options;
};

template<class Base> struct WebEditor : Base {
    Rect bounds() const { return this->frame; }
    ControlState state() const { return {.focused=this->focused(),.enabled=this->enabled()}; }
    void focus() { this->setFocused(true); }
    void blur() { this->setFocused(false); }
};
struct WebDate : WebEditor<DatePicker> {
    std::string iso() const {
        auto v=value();
        char str[32];
        if (elements==DatePickerElements::HourMinute) std::snprintf(str,sizeof str,"%02d:%02d",v.hour,v.minute);
        else std::snprintf(str,sizeof str,"%04d-%02d-%02d",v.year,v.month,v.day);
        return str;
    }
    void update(const std::string& text,bool time) {
        elements = time ? DatePickerElements::HourMinute : DatePickerElements::YearMonthDay;
        format.use24Hour = true;
        config.showFocusRing = false;
        config.cornerRadius = 12;
        if (text==iso()) return; // Preserve partially entered segments on DOM feedback.
        DateTimeValue v;
        if (time) {
            if (std::sscanf(text.c_str(),"%2d:%2d",&v.hour,&v.minute)!=2) return;
        } else if (std::sscanf(text.c_str(),"%4d-%2d-%2d",&v.year,&v.month,&v.day)!=3) return;
        setValue(v.normalized());
    }
};
template<class Base> struct WebList : WebEditor<Base> {
    std::string signature;
    void update(const val& data,int id) {
        const auto rows = data["rows"];
        auto key = val::global("JSON").call<std::string>("stringify",rows) + data["labels"].as<std::string>()
                 + "\n" + data["widths"].as<std::string>();
        if (signature==key) return;
        signature=key;
        auto& cfg=this->config;
        cfg.allowsMultipleSelection=false;
        cfg.allowsColumnResizing=false;
        cfg.headerHeight=34;
        cfg.rowHeight=43;
        cfg.fontSize=14;
        cfg.headerFontSize=12;
        cfg.selectionColor=Vec4::hex(0x224438);
        cfg.alternatingRowBackgrounds=true;
        std::vector<TableColumn> columns;
        auto names=split(data["labels"]);
        cfg.showHeader=!names.empty();
        if (names.empty()) names.push_back("");
        const auto widths=split(data["widths"]);
        for (size_t i=0;i<names.size();++i) {
            const float w = i<widths.size() ? std::strtof(widths[i].c_str(),nullptr) : 0;
            const bool fixed = std::isfinite(w) && w>0;
            columns.push_back({std::to_string(i),names[i],fixed ? w : 72.f,30,0,false,!fixed});
        }
        this->setColumns(std::move(columns));
        std::vector<OutlineNode> roots;
        for (int i=0,n=rows["length"].as<int>();i<n;++i) {
            auto cells=emscripten::vecFromJSArray<std::string>(rows[i]);
            if (cells.empty()) continue;
            OutlineNode node{std::to_string(i),{cells.front()}};
            if constexpr (std::is_same_v<Base,TableView>) node.cells=std::move(cells);
            else {
                node.selectable=false;
                for (size_t j=1;j<cells.size();++j)
                    node.children.push_back({node.id+"-"+std::to_string(j),{cells[j]},36,false});
            }
            roots.push_back(std::move(node));
        }
        this->setRoots(std::move(roots));
        if constexpr (std::is_same_v<Base,TableView>) {
            this->onSelectionChange=[id](auto& ids){ if (!ids.empty()) commit(id,std::stoi(ids.front())); };
        } else this->onExpansionChange=[id](auto& key,bool open){ emit(id,open?"expand":"collapse",std::stoi(key)); };
    }
};

template<class T>
void updatePanel(T& panel,const val& data,int id) {
    const bool open=data["open"].as<bool>();
    if (!open) {
        if (panel.isOpen()) panel.dismiss();
        return;
    }
    if (panel.isOpen()) return;
    auto labels=split(data["labels"]);
    auto title=data["label"].as<std::string>();
    if constexpr (std::is_base_of_v<ios::Alert,T>) {
        AlertOptions options;
        options.headline=title;
        options.informativeText=data["message"].as<std::string>();
        if (labels.empty()) labels.push_back("OK");
        for (int i=0;i<int(labels.size());++i) {
            auto role=i==0 && labels.size()>1 ? AlertActionRole::Cancel :
                data["destructive"].as<bool>() ? AlertActionRole::Destructive : AlertActionRole::Default;
            options.actions.push_back({i,labels[i],role});
        }
        options.defaultActionID=int(labels.size())-1;
        if (labels.size()>1) options.cancelActionID=0;
        panel.present(std::move(options),[id](AlertResult result) {
            emit(id,"close",result.actionID.value_or(-1));
        });
    } else {
        constexpr bool cover=std::is_same_v<T,ios::FullScreenCover>;
        if constexpr (std::is_same_v<T,ios::Popover>) {
            auto a=data["anchor"];
            if (!a.isNull()) panel.sourceView=Rect{a[0].as<float>(),a[1].as<float>(),a[2].as<float>(),a[3].as<float>()};
            panel.preferredContentSize={275,80+30.f*labels.size()};
            panel.compactAdaptation=ios::PresentationAdaptation::None;
        } else if constexpr (!cover) {
            panel.setDetents({ios::PresentationDetent::height(114+30.f*labels.size())});
            panel.preferredContentSize={408,114+30.f*labels.size()};
        }
        panel.onDismiss=[id]{ emit(id,"close",-1); };
        panel.onContentInput=[&panel](const InputEvent& e,Rect) {
            if (e.type==InputEvent::MouseUp) panel.dismiss();
            return true;
        };
        if constexpr (cover) {
            panel.background=[](auto&,DrawList& list,Rect box,ControlState) {
                if (backdrop) list.drawImage(backdrop,box,{.layer=ImageLayer::Overlay,.scale=ImageScale::Fill});
            };
        }
        panel.content=[title,labels](const ElementContext& c,DrawList& list,Rect box,ControlState) {
            auto color=themeFor(c).textPrimary;
            auto clip=Vec4{box.x,box.y,box.w,box.h};
            if constexpr (cover) {
                putTextCmd(c,list,title,box.x+24,box.bottom()-37,23,FontWeight::Semibold,Vec4::hex(0xffffff),0,2,clip);
                putTextCmd(c,list,"sf:xmark",box.right()-33,box.y+34,23,FontWeight::Semibold,Vec4::hex(0xffffff),1,2,clip);
            } else {
                putTextCmd(c,list,title,box.x+21,box.y+28,18,FontWeight::Semibold,color,0,2,clip);
                for (size_t i=0;i<labels.size();++i)
                    putTextCmd(c,list,labels[i],box.x+21,box.y+64+30*i,15,FontWeight::Regular,color,0,2,clip);
                putTextCmd(c,list,"sf:xmark",box.right()-26,box.y+27,14,FontWeight::Medium,color,1,2,clip);
            }
        };
        panel.present(!app.context().reducedMotion);
    }
}

template<class T> Binding extra(int id) {
    auto& item=app.add<T>();
    auto sync=[&item,id](const val& data) {
        constexpr bool panel=std::is_base_of_v<ios::Alert,T> || std::is_base_of_v<ios::Sheet,T>;
        if (data.isNull()) {
            if constexpr (panel) { if (item.isOpen()) item.dismiss(); }
            app.setVisible(item,false);
            return;
        }
        item.frame={data["x"].as<float>(),data["y"].as<float>(),data["width"].as<float>(),data["height"].as<float>()};
        app.setVisible(item,item.frame.w>0 && item.frame.h>0);
        if constexpr (panel) updatePanel(item,data,id);
        else {
            item.setEnabled(!data["disabled"].as<bool>());
            if constexpr (std::is_same_v<T,WebPush>) {
                item.label=data["label"].as<std::string>();
                item.config.cornerRadius=12;
                item.config.fontSize=14;
                item.onClick=[id]{ emit(id,"click"); };
            } else if constexpr (std::is_same_v<T,WebRadio>) {
                item.label=data["label"].as<std::string>();
                item.config.size=18;
                item.config.labelFontSize=14;
                item.setChecked(data["value"].as<int>()!=0,true);
                item.onChange=[id,&item](bool) { item.setChecked(true,true); commit(id,1); };
            } else if constexpr (std::is_same_v<T,WebPopup>) {
                item.controlId = id;
                auto labels=data["labels"].as<std::string>();
                if (labels!=item.options) {
                    item.close();
                    item.options=labels;
                    item.contextMenu.items.clear();
                    int key=0;
                    for (auto label:split(data["labels"])) item.addItem(label,++key);
                }
                item.glassStyle=optics(data);
                item.config.cornerRadius=14;
                item.config.fontSize=14;
                item.setValue(data["value"].as<int>()+1);
                item.onCommit=[id](int key){commit(id,key-1);};
            } else if constexpr (std::is_same_v<T,WebDate>) {
                item.update(data["value"].as<std::string>(),data["time"].as<bool>());
                item.onChange=[&item,id](const DateTimeValue&){
                    for (auto event:{"input","change"})
                        val::module_property("lgEmit")(id,std::string(event),item.iso());
                };
            } else item.update(data,id);
        }
        app.invalidate(item);
    };
    return {sync,[&item]{app.requestFocus(item);}};
}
