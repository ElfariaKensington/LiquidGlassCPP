(() => {
  "use strict";
  const byId = id => document.getElementById(id);
  const vista = byId("vista"), nav = byId("navigation"), query = byId("query");
  const category = byId("category"), slides = byId("slides"), favorite = byId("favorite");
  const sheet = byId("sheet"), title = byId("sheet-title");
  const days = byId("days"), savedOnly = byId("saved-only"), field = byId("trip-name");
  const packs = [0,1,2].map(i => byId("pack" + i));
  const featured = itineraries.slice(0,4);
  const collection = [itineraries[2], itineraries[4], itineraries[1], itineraries[0], itineraries[5], itineraries[3]];
  const categories = category.getAttribute("labels").split("|");
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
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
      name: typeof item?.name === "string" ? clean(item.name) : "",
      packed: packs.map((_,i) => item?.packed?.[i] === true)
    });
  }
  let toastTimer, limit = 6, onlySaved = false, current = 0, selected = null;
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
  let photo, revision = 0, resizeTimer;
  function paint() {
    if (!photo || !vista.hasAttribute("ready")) return;
    const w = vista.clientWidth, h = vista.clientHeight;
    if (!w || !h) return;
    const dpr = Math.min(devicePixelRatio,2,Math.sqrt(3500000/(w*h)),4096/w);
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
    shade(w,0,[[0,.38],[.4,.14],[.78,0]]);
    shade(0,h,[[0,.39],[.35,0],[.55,.06],[1,.51]]);
    if (vista.setBackdrop(painter.getImageData(0,0,canvas.width,canvas.height))) vista.classList.add("loaded");
  }
  async function feature(index) {
    current = (index+featured.length)%featured.length;
    const token = ++revision;
    const route = featured[current], next = featured[(current+1)%featured.length];
    const cover = new Image();
    cover.src = travelImages[route.id];
    try { await cover.decode(); } catch { if (token === revision) announce("Photo unavailable."); return; }
    if (token !== revision) return;
    photo = cover;
    const heading = byId("headline");
    heading.textContent = route.name;
    if (route.name.startsWith("The ")) heading.replaceChildren(text("em","The"), " " + route.name.slice(4));
    byId("region").textContent = route.region;
    byId("intro").textContent = route.intro;
    byId("preview").querySelector("img").src = travelImages[next.id];
    byId("preview").querySelector("strong").textContent = next.name;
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
  byId("preview").onclick = () => feature(current+1);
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
  function card(route) {
    const item = record(route);
    const el = byId("card").content.firstElementChild.cloneNode(true);
    const thumb = el.querySelector("img"), heart = el.querySelector(".save");
    thumb.src = travelImages[route.id];
    thumb.alt = route.alt;
    thumb.style.objectPosition = route.crop.map(v => v*100+"%").join(" ");
    el.querySelector(".duration span").textContent = route.steps.length + " days";
    el.querySelector(".caption small").textContent = route.region;
    el.querySelector(".caption strong").textContent = (nav.value === 2 && item.name) || route.name;
    for (const b of el.querySelectorAll(".cover,.caption")) {
      b.setAttribute("aria-label","View " + route.name + " itinerary");
      b.onclick = () => showTrip(route);
    }
    heart.setAttribute("aria-pressed",String(item.saved));
    heart.setAttribute("aria-label",(item.saved ? "Unsave " : "Save ") + route.name);
    heart.onclick = () => save(route);
    return el;
  }
  function renderTrips() {
    const results = collection.filter(matches);
    const filtered = limit < 6 || onlySaved || category.value !== 0 || !!clean(query.value);
    byId("heading").textContent = ["Explore trips", "Saved trips", "Your planner"][nav.value];
    byId("trips").replaceChildren(...results.map(card));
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
    byId("refine").toggleAttribute("prominent",limit < 6 || onlySaved);
    if (clean(query.value)) query.setAttribute("aria-description",results.length + " matching trips");
    else query.removeAttribute("aria-description");
  }
  function clearFilters() {
    limit = 6;
    onlySaved = false;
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
  query.addEventListener("input",renderTrips);
  query.addEventListener("submit",goToResults);

  function openSheet(mode,heading) {
    title.textContent = heading;
    title.hidden = mode === "detail";
    byId("detail-photo").hidden = mode !== "detail";
    for (const id of ["options","detail","sources"]) byId(id).hidden = id !== mode;
    sheet.setAttribute("aria-labelledby",mode === "detail" ? "route-title" : "sheet-title");
    sheet.showModal();
    sheet.scrollTop = 0;
  }
  sheet.querySelector(".close").onclick = () => sheet.close();
  sheet.addEventListener("click",e => {
    const b=sheet.getBoundingClientRect();
    if (e.clientX<b.left || e.clientX>b.right || e.clientY<b.top || e.clientY>b.bottom) sheet.close();
  });
  sheet.addEventListener("close",()=>{selected=null;});
  const updateLimit = () => { byId("day-label").textContent = days.value + " days"; };
  days.addEventListener("input",updateLimit);
  byId("refine").addEventListener("click",() => {
    days.value = limit;
    savedOnly.checked = onlySaved;
    updateLimit();
    openSheet("options","Filter trips");
  });
  byId("restore").onclick = () => { days.value=6; savedOnly.checked=false; updateLimit(); };
  byId("apply").addEventListener("click",() => {
    limit = days.value;
    onlySaved = savedOnly.checked;
    renderTrips();
    sheet.close();
  });
  function updatePacked() {
    const n = packs.filter(box=>box.checked).length;
    byId("packed").textContent = n + " of " + packs.length;
    byId("progress").value = n;
  }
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
    field.value = item.name || route.name;
    packs.forEach((box,i)=>{box.checked=item.packed[i];});
    updatePacked();
    byId("add-trip").textContent = item.planned ? "Remove from planner" : "Add to planner";
    openSheet("detail",route.name);
  }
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
    const item = record(selected);
    item.planned = !item.planned;
    announce(item.planned ? "Added to your planner" : "Removed from your planner");
    store();
    renderTrips();
    sheet.close();
  });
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
