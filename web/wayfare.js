(() => {
  "use strict";
  const byId = id => document.getElementById(id);
  const vista = byId("vista"), nav = byId("navigation"), query = byId("query");
  const category = byId("category"), slides = byId("slides"), favorite = byId("favorite");
  const sheet = byId("sheet"), title = byId("sheet-title");
  const days = byId("days"), savedOnly = byId("saved-only"), field = byId("trip-name");
  const packs = [0,1,2].map(i => byId("pack" + i));
  const featured = itineraries.slice(0,4);
  const coordinates = ["46°36′ N   11°44′ E","35°01′ N   135°46′ E","40°38′ N   14°36′ E","31°06′ N   4°01′ W"];
  const views = ["route","plan","packing","journal"];
  const agenda = ["start-date","start-time","party","notes"];
  const local = new Date();
  const today = [local.getFullYear(),String(local.getMonth()+1).padStart(2,"0"),String(local.getDate()).padStart(2,"0")].join("-");
  const collection = [itineraries[2], itineraries[4], itineraries[1], itineraries[0], itineraries[5], itineraries[3]];
  const categories = category.getAttribute("labels").split("|");
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  document.addEventListener("keydown", e => {
    if (e.key === "Tab") document.documentElement.classList.add("keyboard");
  },true);
  document.addEventListener("pointerdown", () => document.documentElement.classList.remove("keyboard"),true);
  const clean = t => String(t || "").replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/gu, " ")
    .replace(/\s+/gu," ").trim().normalize("NFC");
  const normalize = text => clean(text).normalize("NFD").replace(/\p{M}/gu,"").toLowerCase();
  const text = (tag, content) => {
    const element = document.createElement(tag);
    element.textContent = content;
    return element;
  };

  // Persist just the visitor's choices. All route content comes from the collection.
  const key = "wayfare.trips.v1";
  const records = new Map();
  let cached;
  try { cached = JSON.parse(localStorage.getItem(key)); } catch {}
  for (const route of itineraries) {
    const item = cached?.[route.id];
    records.set(route.id, {
      saved: item?.saved === true, planned: item?.planned === true,
      "start-date": /^\d{4}-\d\d-\d\d$/.test(item?.["start-date"]) ? item["start-date"] : today,
      "start-time": /^\d\d:\d\d$/.test(item?.["start-time"]) ? item["start-time"] : "09:00",
      party: Number.isInteger(item?.party) && item.party>=0 && item.party<5 ? item.party : 0,
      notes: typeof item?.notes === "string" ? item.notes : "",
      name: typeof item?.name === "string" ? clean(item.name) : "",
      packed: packs.map((_,i) => item?.packed?.[i] === true)
    });
  }
  let toastTimer, limit = 6, onlySaved = false, shortest = false, current = 0, selected = null, results = [];
  const record = route => records.get(route.id);
  function announce(message) {
    clearTimeout(toastTimer);
    byId("feedback").textContent = message;
    toastTimer = setTimeout(() => { byId("feedback").textContent = ""; }, 2200);
  }
  function store() {
    try { localStorage.setItem(key, JSON.stringify(Object.fromEntries(records))); }
    catch { announce("Your changes will last for this visit only."); }
  }
  function syncFavorite() {
    const route = featured[current], active = record(route).saved;
    favorite.setAttribute("aria-pressed", String(active));
    favorite.setAttribute("aria-label", (active ? "Unsave " : "Save ") + route.name);
    favorite.setAttribute("icon", active ? "heart.fill" : "heart");
  }
  function save(route) {
    const item = record(route);
    item.saved = !item.saved;
    announce(item.saved ? route.name + " saved" : "Removed from saved trips");
    store();
    syncFavorite();
    renderTrips();
  }

  // Render the same cover crop for the page and the refracting WebGL controls.
  const canvas = document.createElement("canvas");
  const painter = canvas.getContext("2d", {willReadFrequently:true});
  let photo, revision = 0, resizeTimer, painted;
  function paint() {
    if (!photo || !vista.hasAttribute("ready")) return;
    const w = vista.clientWidth, h = vista.clientHeight;
    if (!w || !h) return;
    const dpr = Math.min(devicePixelRatio,2,Math.sqrt(3500000/(w*h)),4096/w);
    // Decode, lg-ready and ResizeObserver can all complete for the same crop.
    if (painted?.photo===photo && painted.w===w && painted.h===h && painted.dpr===dpr) return;
    canvas.width = Math.round(w*dpr);
    canvas.height = Math.round(h*dpr);
    painter.scale(dpr,dpr);
    const scale = Math.max(w/photo.naturalWidth,h/photo.naturalHeight);
    const width = photo.naturalWidth*scale, height = photo.naturalHeight*scale;
    const [fx,fy] = featured[current].crop;
    painter.drawImage(photo, (w-width)*fx, (h-height)*fy, width, height);
    const shade = (x,y,stops) => {
      const grad = painter.createLinearGradient(0,0,x,y);
      for (const [at,alpha] of stops) grad.addColorStop(at, "rgba(6,21,20,"+alpha+")");
      painter.fillStyle = grad;
      painter.fillRect(0,0,w,h);
    };
    shade(w,0,[[0,.42],[.35,.19],[.75,0]]);
    shade(0,h,[[0,.4],[.32,.01],[.58,.09],[.85,.37],[1,.52]]);
    if (w<=730) {
      // Text extends beyond the shaded left edge of a narrow photo crop.
      shade(0,h,[[0,.12],[.25,0],[.42,.26],[.65,.42],[.82,0]]);
    }
    if (vista.setBackdrop(painter.getImageData(0,0,canvas.width,canvas.height))) {
      painted = {photo,w,h,dpr};
      vista.classList.add("loaded");
    }
  }
  const previews = featured.map((route,index)=>{
    const tile = document.createElement("button");
    tile.setAttribute("aria-label","Show " + route.name);
    const img = new Image();
    img.alt = "";
    img.src = travelImages[route.id];
    img.style.objectPosition = route.crop.map(x=>x*100+"%").join(" ");
    tile.append(img);
    tile.onclick = () => feature(index);
    byId("film").append(tile);
    return {tile,img};
  });
  async function feature(index) {
    current = (index+featured.length)%featured.length;
    const token = ++revision;
    const route = featured[current], cover = previews[current].img;
    try { await cover.decode(); } catch { if (token === revision) announce("Photo unavailable."); return; }
    if (token !== revision) return;
    photo = cover;
    const heading = byId("headline");
    heading.textContent = route.name.replace(/^The /,"");
    vista.dataset.place = route.id;
    byId("length").textContent = route.steps.length+" days";
    byId("coordinates").textContent = coordinates[current];
    byId("number").textContent = String(current+1).padStart(2,"0");
    byId("region").textContent = route.region;
    byId("intro").textContent = route.intro;
    previews.forEach(({tile},i)=>tile.setAttribute("aria-current",String(i===current)));
    slides.value = current;
    syncFavorite();
    paint();
    if (!reduced.matches) {
      heading.parentElement.animate([{opacity:.15,transform:"translateY(8px)"},{opacity:1,transform:"none"}],
        {duration:330,easing:"ease-out"});
    }
  }
  new ResizeObserver(() => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(paint,85);
  }).observe(vista);
  vista.addEventListener("lg-ready",paint);
  byId("arrows").addEventListener("change",e => feature(current + (e.target.value ? 1 : -1)));
  byId("more").addEventListener("change",e=>{
    const route = featured[current];
    if (e.target.value===3) { byId("credits").click(); return; }
    const panel = byId(["facts","daily","photo"][e.target.value]);
    panel.textContent = route.name;
    panel.setAttribute("labels",panel.id==="daily" ?
      route.steps.map(([stop],i)=>("Day "+(i+1)+"   "+stop)).join("|") :
      [route.region,route.category+" · "+route.steps.length+" days",coordinates[current]].join("|"));
    panel.open=true;
  });
  slides.addEventListener("change",() => feature(slides.value));
  favorite.addEventListener("click",() => save(featured[current]));
  byId("explore").addEventListener("click",() => showTrip(featured[current]));

  function matches(route) {
    const item = record(route), term = normalize(query.value);
    if ((nav.value === 1 || onlySaved) && !item.saved) return false;
    if (nav.value === 2 && !item.planned) return false;
    if (category.value && route.category !== categories[category.value]) return false;
    if (route.steps.length > limit) return false;
    return !term || normalize([route.name,route.region,route.category,item.name,...route.steps.map(d=>d[0])].join(" ")).includes(term);
  }
  const cards = new Map();
  function createCard(route) {
    const el = byId("card").content.firstElementChild.cloneNode(true);
    const thumb = el.querySelector("img"), heart = el.querySelector(".save");
    thumb.src = travelImages[route.id];
    thumb.alt = route.alt;
    thumb.style.objectPosition = route.crop.map(v => v*100+"%").join(" ");
    el.querySelector(".duration span").textContent = route.steps.length + " days";
    el.querySelector(".caption small").textContent = route.region;
    for (const b of el.querySelectorAll(".cover,.caption")) {
      b.setAttribute("aria-label","View " + route.name + " itinerary");
      b.onclick = () => showTrip(route);
    }
    heart.onclick = () => save(route);
    cards.set(route,el);
    return el;
  }
  function card(route) {
    const item = record(route), el = cards.get(route) || createCard(route);
    const label = el.querySelector(".caption strong"), heart = el.querySelector(".save");
    const name = (nav.value === 2 && item.name) || route.name;
    if (label.textContent !== name) label.textContent = name;
    if (heart.getAttribute("aria-pressed") !== String(item.saved)) {
      heart.setAttribute("aria-pressed",String(item.saved));
      heart.setAttribute("aria-label",(item.saved ? "Unsave " : "Save ") + route.name);
    }
    return el;
  }
  const compactTable = matchMedia("(max-width: 465px)");
  function updateTable() {
    const table = byId("trip-table"), compact = compactTable.matches;
    table.setAttribute("labels", compact ? "Journey|Country|Days" : "Journey|Region|Days");
    table.style.height = 36 + 43*results.length + "px";
    table.rows = results.map(route=>[route.name,compact ? route.region.split(", ").at(-1) : route.region,
                                     String(route.steps.length)]);
  }
  compactTable.addEventListener("change",updateTable);
  function renderTrips() {
    const previous = results;
    results = collection.filter(matches);
    if (shortest) results.sort((a,b)=>a.steps.length-b.steps.length);
    const filtered = limit < 6 || onlySaved || shortest || category.value !== 0 || !!clean(query.value);
    byId("heading").textContent = ["All journeys", "Saved trips", "Your planner"][nav.value];
    byId("total").textContent = String(results.length).padStart(2,"0");
    byId("trips").hidden = byId("layout").value === 1;
    byId("index-view").hidden = !byId("trips").hidden || !results.length;
    const nodes = results.map(card);
    if (previous.length !== results.length || results.some((route,i)=>route!==previous[i])) {
      updateTable();
      byId("trips").replaceChildren(...nodes);
    }
    byId("empty").hidden = !!results.length;
    const info = filtered ? ["No trips found","Try another destination or a longer trip."] :
      nav.value === 1 ? ["Save a trip for later","Use the heart on a trip to keep it here."] :
      ["Choose your first trip","Open an itinerary and add it to your planner."];
    byId("empty").querySelector("h3").textContent = info[0];
    byId("empty").querySelector("p").textContent = info[1];
    byId("match").textContent = results.length + (results.length === 1 ? " trip" : " trips")
      + (clean(query.value) ? " for “" + clean(query.value) + "”" : "")
      + (limit < 6 ? " · Up to " + limit + " days" : "") + (onlySaved ? " · Saved only" : "");
    byId("match").parentElement.hidden = !filtered;
    byId("refine").toggleAttribute("prominent",limit < 6 || onlySaved || shortest);
    if (clean(query.value)) query.setAttribute("aria-description",results.length + " matching trips");
    else query.removeAttribute("aria-description");
  }
  function clearFilters() {
    limit = 6;
    onlySaved = false;
    shortest = false;
    category.value = 0;
    query.value = "";
    renderTrips();
  }
  const goToResults = () => byId("collection").scrollIntoView({behavior:reduced.matches ? "instant" : "smooth"});
  byId("clear").onclick = clearFilters;
  byId("back").onclick = () => { nav.value=0; clearFilters(); };
  for (const link of document.querySelectorAll(".wordmark")) link.onclick = e => {
    e.preventDefault();
    nav.value = 0;
    clearFilters();
    window.scrollTo({top:0,behavior: reduced.matches ? "instant" : "smooth"});
  };
  nav.addEventListener("change",() => {
    clearFilters();
    if (nav.value !== 0) goToResults();
  });
  category.addEventListener("change",renderTrips);
  byId("layout").addEventListener("change",renderTrips);
  byId("trip-table").addEventListener("change",e=>{
    if (results[e.target.value]) showTrip(results[e.target.value]);
  });
  query.addEventListener("input",renderTrips);
  query.addEventListener("submit",goToResults);

  function openSheet(mode,heading) {
    title.textContent = heading;
    title.hidden = mode === "detail";
    for (const id of ["options","detail","sources"]) byId(id).hidden = id !== mode;
    sheet.setAttribute("aria-labelledby",mode === "detail" ? "route-title" : "sheet-title");
    if (!sheet.open) sheet.showModal();
    sheet.scrollTop = 0;
  }
  sheet.querySelector(".close").onclick = () => sheet.close();
  sheet.addEventListener("click",e => {
    if (e.target !== sheet) return;
    const b=sheet.getBoundingClientRect();
    if (e.clientX<b.left || e.clientX>b.right || e.clientY<b.top || e.clientY>b.bottom) sheet.close();
  });
  sheet.addEventListener("close",()=>{ selected=null; byId("clear-check").open=false; });
  const updateLimit = () => { byId("day-label").textContent = days.value + " days"; };
  days.addEventListener("input",updateLimit);
  byId("refine").addEventListener("click",() => {
    days.value = limit;
    savedOnly.checked = onlySaved;
    byId("original-order").checked = !shortest;
    byId("short-order").checked = shortest;
    updateLimit();
    openSheet("options","Filter trips");
  });
  byId("restore").onclick = () => {
    days.value=6;
    savedOnly.checked=false;
    byId("original-order").checked=true;
    byId("short-order").checked=false;
    updateLimit();
  };
  byId("apply").addEventListener("click",() => {
    limit = days.value;
    onlySaved = savedOnly.checked;
    shortest = byId("short-order").checked;
    renderTrips();
    sheet.close();
  });
  function updatePacked() {
    const n = packs.filter(box=>box.checked).length;
    byId("packed").textContent = n + " of " + packs.length;
    byId("progress").value = n;
  }
  function setChapter(index) {
    byId("sections").value=index;
    byId("compact-sections").value=index;
    views.forEach((name,i)=>byId(name).hidden=i!==index);
    byId("clear-check").open=false;
    sheet.querySelector(".pages").scrollTop=0;
  }
  for(const panel of ["sections","compact-sections"])
    byId(panel).addEventListener("change",e=>setChapter(e.target.value));
  byId("turn").addEventListener("change",e=>{
    const pos=collection.indexOf(selected);
    showTrip(collection[(pos+(e.target.value?1:-1)+collection.length)%collection.length]);
  });
  function showTrip(route) {
    selected = route;
    const details = byId("detail-photo");
    details.querySelector("img").src = travelImages[route.id];
    details.querySelector("small").textContent = route.region + " · " + route.steps.length + " days";
    details.querySelector("h2").textContent = route.name;
    details.querySelector("h2").id = "route-title";
    byId("description").textContent = route.intro;
    byId("stops").replaceChildren(...route.steps.map(([place,detail],i)=>{
      const li = document.createElement("li");
      li.append(text("span","Day "+(i+1)),text("strong",place),text("p",detail));
      return li;
    }));
    const item = record(route);
    byId("turn").textContent = (collection.indexOf(route)+1)+" / "+collection.length;
    for (const id of agenda) byId(id).value = item[id];
    byId("extras").rows=[
      ["Travel essentials","Passport or ID","Copies of reservations","Local transport card"],
      route.category==="Nature" ? ["Outdoors","Refillable bottle","Light rain jacket","Sun protection"] :
        route.category==="Coast" ? ["By the sea","Sun protection","Quick-dry towel","Swimwear"] :
          ["In the city","Transit pass","Day bag","Compact umbrella"]
    ];
    setChapter(0);
    field.value = item.name || route.name;
    packs.forEach((box,i)=>{box.checked=item.packed[i];});
    updatePacked();
    byId("add-trip").textContent = item.planned ? "Remove trip" : "Add to planner";
    openSheet("detail",route.name);
  }
  for (const id of agenda) byId(id).addEventListener("input",()=>{
    if (!selected) return;
    record(selected)[id] = byId(id).value;
    store();
  });
  byId("reset-pack").onclick=()=>{ byId("clear-check").open=true; };
  byId("clear-check").addEventListener("close",e=>{
    if (!selected || e.detail!==1) return;
    record(selected).packed.fill(false);
    packs.forEach(box=>box.checked=false);
    updatePacked();
    store();
  });
  field.addEventListener("input",()=>{
    if (!selected) return;
    record(selected).name = clean(field.value);
    store();
    if (nav.value === 2) renderTrips();
  });
  packs.forEach((box,i)=>box.addEventListener("change",()=>{
    if (!selected) return;
    record(selected).packed[i]=box.checked;
    updatePacked();
    store();
  }));
  byId("add-trip").addEventListener("click",()=>{
    if (!selected) return;
    if (record(selected).planned) {
      byId("decision").showModal();
      byId("remove").open=true;
    } else togglePlan();
  });
  byId("decision").addEventListener("cancel",e=>{ e.preventDefault(); byId("remove").open=false; byId("decision").close(); });
  byId("remove").addEventListener("close",e=>{
    byId("decision").close();
    if (selected && e.detail===1) togglePlan();
  });
  function togglePlan() {
    const item = record(selected);
    item.planned = !item.planned;
    announce(item.planned ? "Added to your planner" : "Removed from your planner");
    store();
    renderTrips();
    sheet.close();
  }
  byId("credits").onclick = () => {
    byId("sources").replaceChildren(...itineraries.map(route=>{
      const a = text("a",route.name);
      a.href = "https://unsplash.com/photos/" + route.credit;
      a.target="_blank"; a.rel="noopener noreferrer";
      a.append(text("span","Unsplash ↗"));
      return a;
    }));
    openSheet("sources","Photography");
  };
  for (const surface of document.querySelectorAll("lg-surface")) {
    surface.addEventListener("lg-error", () => announce("This site needs WebGL 2. Check your browser settings."));
  }
  feature(0);
  renderTrips();
})();
