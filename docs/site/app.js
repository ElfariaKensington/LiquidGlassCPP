(() => {
'use strict';
const {pages,api,revs,repo}=window.manual;
const $=s=>document.querySelector(s), all=s=>Array.from(document.querySelectorAll(s));
const e=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
const path={
desktop:'M4 4h16a2 2 0 0 1 2 2v10H2V6a2 2 0 0 1 2-2ZM12 16v4m-5 0h10',
phone:'M7 2h10q2 0 2 2v16q0 2-2 2H7q-2 0-2-2V4q0-2 2-2ZM11 19h2M10 5h4',
globe:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0ZM2 12h20M12 2C6 7 6 17 12 22C18 17 18 7 12 2Z',
search:'M18 10a8 8 0 1 1-16 0 8 8 0 1 1 16 0ZM16 16l6 6',
menu:'M3 6h18M3 12h18M3 18h18',x:'M5 5l14 14M19 5 5 19',
moon:'M21 13A9 9 0 0 1 11 3a9.4 9.4 0 1 0 10 10Z',
sun:'M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0ZM12 2v2m0 16v2M2 12h2m16 0h2M5 5l1 1m12 12 1 1M5 19l1-1M18 6l1-1',
github:'M12 2A10 10 0 0 0 8.8 21.5c.5.1.7-.2.7-.5v-2q-3.3.7-4.1-1.6l-1.2-1.5q.6-.4 1.8.6t3.6.8q.2-1 .8-1.5C7 15.5 5 14 5 10.4q0-1.7 1.3-3.1Q6 6 6.6 4.7q1.4-.1 3.3 1a10 10 0 0 1 4.3 0q2-1.1 3.2-1 .7 1.4.3 2.6Q19 8.7 19 10.4q0 4.5-5.4 5.4 1 1 1 2V21q0 .7.7.5A10 10 0 0 0 12 2Z',
copy:'M10 9h10v12H10q-1 0-1-1V10q0-1 1-1ZM15 6V3H4v12h2',
link:'M10 13q2 3 5 0l5-5a4 4 0 0 0-6-6l-3 3M14 11q-2-3-5 0l-5 5a4 4 0 0 0 6 6l3-3',
book:'M12 6Q8 3 2 4v15q6-1 10 1 4-2 10-1V4q-6-1-10 2v14',
grid:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
code:'M7 7l-5 5 5 5M17 7l5 5-5 5M14 4l-4 16',
layers:'M2 7l10-5 10 5-10 5ZM2 12l10 5 10-5M2 17l10 5 10-5',
branch:'M8 5a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM8 19a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM20 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0ZM6 7v10m12-9q0 7-6 7t-6 2',
next:'M9 5l7 7-7 7',go:'M5 12h14m-6-6 6 6-6 6',external:'M14 3h7v7m0-7L10 14M10 5H4v15h15v-6',
tune:'M3 6h8m4 0h6M3 12h2m4 0h12M3 18h10m4 0h4M11 4h4v4h-4zM5 10h4v4H5zM13 16h4v4h-4z',
download:'M12 3v13m-5-5 5 5 5-5M3 16v5h18v-5',reset:'M4 10a8 8 0 1 1 2 8M4 4v6h6',
file:'M5 3h9l5 5v13H5zM14 3v6h5M9 12h6m-6 4h6',
check:'M4 12l5 5L20 6'};
const icon=k=>'<svg aria-hidden="true" viewBox="0 0 24 24" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" fill="'+(k==='github'?'currentColor':'none')+'"><path d="'+(path[k]||path.book)+'"/></svg>';
all('[data-icon]').forEach(n=>n.innerHTML=icon(n.dataset.icon));
const byBranch={main:'Desktop',ios:'iOS',web:'Web'},iconB={main:'desktop',ios:'phone',web:'globe'};
const groupIcon=g=>({'Getting started':'book','Essentials':'layers','Reference':'code','Operations':'tune','In depth':'file','UIKit':'phone','Presentations':'layers','Building screens':'layers'}[g]||'grid');
const groups=(list,f)=>list.reduce((m,a)=>{(m[f(a)]??=[]).push(a);return m},Object.create(null));
const titles=Object.keys(pages);
const slug=s=>s.toLowerCase().replaceAll(/[^a-z0-9]+/g,'-').replace(/^-|-$/g,'')||'section';
const navby={};
for(const b in byBranch){
 const list=groups(titles.filter(k=>pages[k].b===b&&pages[k].n),k=>pages[k].g);
 navby[b]=['Getting started','Essentials','Building screens','Independent controls','Controls','Presentations','UIKit',...Object.keys(list).filter(g=>g.startsWith('HTML')),'Operations','Reference','In depth'].flatMap(g=>list[g]||[]);
}
let branch='',route='',page,anchors=[],mobile=false,blobUrl;
const side=$('#side'),right=$('#right'),article=$('#article'),finder=$('#finder'),query=$('#query'),results=$('#results');
function theme(dark){document.documentElement.classList.toggle('dark',dark);$('#theme').innerHTML=icon(dark?'sun':'moon');try{localStorage.manualMode=dark?'dark':'light'}catch{}}
let mode;try{mode=localStorage.manualMode}catch{}
theme(mode?mode==='dark':matchMedia('(prefers-color-scheme:dark)').matches);
$('#theme').onclick=()=>theme(!document.documentElement.classList.contains('dark'));
if(!/Mac|iPhone|iPad/.test(navigator.platform))$('#search kbd').textContent='Ctrl K';
function menu(open){
 mobile=open;document.body.classList.toggle('nav-open',open);$('#menu').innerHTML=icon(open?'x':'menu');
 $('#menu').setAttribute('aria-expanded',open);$('#menu').setAttribute('aria-label',open?'Close navigation':'Open navigation');
 if(open)revealNav();
}
$('#menu').onclick=()=>menu(!mobile);$('#shade').onclick=()=>menu(false);
side.onclick=ev=>{if(ev.target.closest('a'))menu(false)};
function revealNav(){
 const a=side.querySelector('[aria-current]');
 if(!a)return;
 const pos=a.offsetTop-side.scrollTop;
 if(pos<20||pos>side.clientHeight-54)side.scrollTop=Math.max(0,a.offsetTop-side.clientHeight*.45);
}
function nav(changed){
 const list=navby[branch],active=page.kind?branch+'/api':route;
 if(changed){
 side.innerHTML=Object.entries(groups(list,k=>pages[k].g)).map(([g,keys])=>'<h3>'+icon(groupIcon(g))+e(g)+'</h3>'+keys.map(k=>'<a href="#'+k+'">'+e(pages[k].n)+'</a>').join('')).join('');
 side.scrollTop=0;
 }
 side.querySelector('[aria-current]')?.removeAttribute('aria-current');
 side.querySelector('[href="#'+active+'"]')?.setAttribute('aria-current','page');revealNav();
 const slug=route.split('/')[1];
 all('.branches a').forEach(a=>{
 const b=a.dataset.b;
 if(b===branch)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');
 a.href='#'+b+'/'+(pages[b+'/'+slug]?slug:slug.startsWith('lg-')?'controls':page.kind?'api':'start');
 });
 $('.brand').href='#'+branch+'/start';
 $('#github').href=repo+'/tree/'+branch;
 $('#crumb').innerHTML='<a href="#'+branch+'/start">'+icon(iconB[branch])+byBranch[branch]+'</a>'+icon('next')+(page.kind?'<a href="#'+branch+'/api">C++ API</a>'+icon('next')+e(page.c):e(page.g));
 const link=(k,dir)=>k?'<a class="jump" href="#'+k+'"><small>'+dir+'</small>'+e(pages[k].n||pages[k].t)+'</a>':'<span></span>';
 const idx=list.indexOf(route);
 $('#pager').innerHTML=idx>=0?link(list[idx-1],'← Previous')+link(list[idx+1],'Next →'):link(branch+'/api','← Reference')+link(branch+'/controls','Browse →');
}
const filterBox=(label,n)=>'<label class="filter">'+icon('search')+'<input type="search" placeholder="'+label+'" aria-label="'+label+'"><span>'+n+'</span></label><p hidden class="empty">No matches. Try a shorter name or search all guides.</p>';
function catalog(){
 const list=Object.entries(api[branch]).sort((a,b)=>a[0].localeCompare(b[0]));
 return '<h1>'+page.t+'</h1><p>'+e(page.d)+'</p><div class="related"><a href="#'+branch+'/functions">Functions & aliases →</a><a href="#'+branch+'/controls">Control finder →</a></div>'+filterBox('Filter '+list.length+' types by name or header',list.length)+Object.entries(groups(list,o=>pages[o[1]].c)).map(([g,v])=>'<section><h2>'+e(g)+'</h2><div class="catalog">'+v.map(([name,k])=>'<a class="row" data-match="'+e(pages[k].a)+'" href="#'+k+'">'+e(name.slice(4))+'<small>'+pages[k].kind+' · '+pages[k].src.split('#')[0].slice(4)+'</small></a>').join('')+'</div></section>').join('');
}
const memberId=(m,i)=>'m-'+slug(m[1])+'-'+i;
function apiLink(name){const k=api[branch][name];return k?'<a href="#'+k+'">'+e(name)+'</a>':e(name)}
function sigText(s,n){
 const i=s.indexOf(n);
 if(i<0)return e(s);
 const refs=s=>s.split(/(\b[A-Z]\w*\b)/).map(t=>{
 if(!/^[A-Z]/.test(t)||t.length===1)return e(t);
 const type=[(page.t.startsWith('lg::ios::')?'lg::ios::':'lg::')+t,'lg::'+t].find(t=>api[branch][t]&&page.t!==t);
 return type?'<a href="#'+api[branch][type]+'">'+e(t)+'</a>':e(t);
 }).join('');
 return refs(s.slice(0,i))+'<b>'+e(n)+'</b>'+refs(s.slice(i+n.length));
}
function reference(){
 const name=page.t,short=name.replace(/^lg::/,'');
 let html='<h1 class="'+(page.kind?'type':'')+'">'+e(name)+'</h1>';
 if(page.kind){
 const parent=name.split('::').slice(0,-1).join('::'),child=Object.keys(api[branch]).filter(n=>n.startsWith(name+'::')&&!n.slice(name.length+2).includes('::'));
 html+='<p><span class="badge">'+page.kind+'</span> &nbsp;<code>'+e(page.src.split('#')[0].slice(4))+'</code></p>';
 if(page.d)html+='<p>'+e(page.d)+'</p>';
 if(page.base.length)html+='<p>Extends '+page.base.map(apiLink).join(', ')+'</p>';
 if(api[branch][parent])html+='<p>Declared inside '+apiLink(parent)+'</p>';
 if(child.length)html+='<div class="related">Nested types '+child.map(apiLink).join(' ')+'</div>';
 const term=short.startsWith('ios::')?short.slice(5):short;
 const rel=navby[branch].filter(k=>pages[k].x&&k!==branch+'/branches'&&(pages[k].a.split(' ').includes(short)||new RegExp('\\b'+term+'\\b').test(pages[k].x))).sort((a,b)=>Number(b.includes('/lg-'))-Number(a.includes('/lg-'))).slice(0,4);
 if(rel.length)html+='<h3>Related guides</h3><div class="related">'+rel.map(k=>'<a href="#'+k+'">'+e(pages[k].t)+' →</a>').join('')+'</div>';
 }else html+='<p>'+e(page.d)+'</p>';
 if(!page.m.length)return html+'<p>See the header for this type’s declaration and usage.</p>';
 if(page.m.length>6)html+=filterBox('Filter declarations',page.m.length);
 const g=groups(page.m.map((m,i)=>({m,i})),r=>r.m[0]);
 return html+Object.entries(g).map(([title,rows])=>'<section><h2>'+e(title)+'</h2>'+rows.map(({m,i})=>{
 const [,n,s,desc,file,line]=m,id=memberId(m,i);
 return '<div id="'+id+'" class="sig row"><span class="tools"><a href="'+repo+'/blob/'+branch+'/src/'+file+'#L'+line+'" target="_blank" rel="noopener" title="Open '+file+' line '+line+'">L'+line+'</a><a href="#'+route+'/'+id+'" aria-label="Link to '+e(n)+'">'+icon('link')+'</a><button class="signature" title="Copy declaration" aria-label="Copy '+e(n)+'">'+icon('copy')+'</button></span><code>'+sigText(s,n)+'</code>'+(desc?'<p>'+e(desc)+'</p>':'')+'</div>';
 }).join('')+'</section>').join('');
}

function setupFilter(){
 const box=$('.filter input');if(!box)return;
 const rows=all('.row').map(n=>[n,normalize(n.textContent+' '+(n.dataset.match||''))]);
 box.oninput=()=>{
 const words=terms(box.value);let count=0;
 for(const [r,txt] of rows){r.hidden=!words.every(t=>txt.includes(t));if(!r.hidden)count++}
 $('.filter span').textContent=count;$('.empty').hidden=count!==0;
 all('article section').forEach(el=>el.hidden=!el.querySelector('.row:not([hidden])'));
 anchors.forEach(([el,a])=>a.hidden=!!el.closest('[hidden]'));tocScroll();
 };
}
function source(){return repo+'/blob/'+branch+'/'+(page.src||(branch==='web'?'web/README.md':branch==='ios'?'IOS.md':'CUSTOMIZATION.md'))}
function contents(){
 const taken=new Set();let arr=[];
 all('article h2').forEach(el=>{
 const text=el.textContent;let id=slug(text);while(taken.has(id))id+='-2';taken.add(id);el.id=id;arr.push([el,text]);
 const a=document.createElement('a');a.href='#'+route+'/'+id;a.className='anchor';a.textContent='#';a.setAttribute('aria-label','Link to '+text);el.appendChild(a);
 });
 right.innerHTML=(arr.length?'<h3>On this page</h3>'+arr.map(([el,t])=>'<a class="local" href="#'+route+'/'+el.id+'">'+e(t)+'</a>').join('')+'<hr>':'')+
 '<a target="_blank" rel="noopener" href="'+source()+'">'+icon('external')+'View source</a><button id="permalink">'+icon('link')+'Copy page link</button><div class="info">'+icon('branch')+branch+' <code>'+revs[branch]+'</code></div>';
 $('#permalink').onclick=ev=>copy(ev.currentTarget,location.href);
 right.scrollTop=0;const a=all('#right .local');anchors=arr.map(([el,t],i)=>[el,a[i]]);
}
function tocScroll(){
 let i=-1;const top=$('#top').offsetHeight+52;
 anchors.forEach(([el,a],idx)=>{if(!a.hidden&&(el.getBoundingClientRect().top<top||i<0))i=idx});
 anchors.forEach(([,a],idx)=>a.classList.toggle('current',i===idx));
}
let queued=false;window.addEventListener('scroll',()=>{if(!queued){queued=true;requestAnimationFrame(()=>{queued=false;tocScroll()})}},{passive:true});
function scriptURL(){
 if(!window.embeddedLG)return new URL('liquid-glass.js',document.baseURI).href;
 if(!blobUrl)blobUrl=URL.createObjectURL(new Blob([window.embeddedLG],{type:'text/javascript'}));
 return blobUrl;
}
function example(){
 const target=$('#live');
 target.innerHTML='<div class="bar"><span>Live example</span><button>'+icon('reset')+'Reset</button></div>';
 function load(){
 const f=document.createElement('iframe');
 f.title=page.t+' interactive example';f.style.height=page.height+'px';
 f.srcdoc=page.live.replace('src="liquid-glass.js"','src="'+scriptURL()+'"');
 target.querySelector('iframe')?.remove();target.appendChild(f);
 }
 load();target.querySelector('button').onclick=load;
 $('.download').innerHTML=icon('download')+'Download liquid-glass.js';
 $('.download').onclick=()=>{const a=document.createElement('a');a.href=scriptURL();a.download='liquid-glass.js';a.click()};
}
function guide(){
 article.innerHTML='<h1>'+e(page.t)+'</h1>'+page.h;
 if(route.endsWith('/start')){
 const p=article.querySelector('p'),intro=document.createElement('section');intro.className='intro';article.prepend(intro);
 intro.append(article.querySelector('h1'),p);p.className='lead';
 intro.insertAdjacentHTML('beforeend','<div class="art" aria-hidden="true"><i></i><i></i><i>'+icon(iconB[branch])+'</i></div>');
 intro.insertAdjacentHTML('afterend','<div class="strip"><a href="#'+branch+'/controls">'+icon('grid')+(branch==='web'?'Component catalog':'Control finder')+'</a><a href="#'+branch+'/api">'+icon('code')+'C++ API</a><a href="#'+branch+'/branches">'+icon('branch')+'Compare branches</a></div>');
 }
 all('.copy').forEach(btn=>btn.innerHTML=icon('copy')+'Copy');
 all('article a[href^="https:"]').forEach(a=>{a.target='_blank';a.rel='noopener'});
 if(page.live)example();
}
async function copy(btn,text){
 const old=btn.innerHTML,iconOnly=btn.classList.contains('signature');
 let ok=false;
 try{await navigator.clipboard.writeText(text);ok=true}catch{
 const q=document.createElement('textarea');q.value=text;q.style.cssText='position:fixed;opacity:0';document.body.append(q);q.select();
 try{ok=document.execCommand('copy')}catch{}q.remove();btn.focus({preventScroll:true});
 }
 if(!ok){window.prompt('Copy this text',text);return}
 btn.innerHTML=icon('check')+(iconOnly?'':'Copied');btn.disabled=true;setTimeout(()=>{btn.innerHTML=old;btn.disabled=false},1300);
}
article.onclick=ev=>{
 const btn=ev.target.closest('button');if(!btn)return;
 const wrap=btn.closest('.example');
 if(btn.matches('.expand')){
 const pressed=btn.getAttribute('aria-pressed')==='true';btn.setAttribute('aria-pressed',!pressed);btn.textContent=pressed?'Full program':'Snippet';
 wrap.querySelectorAll('pre').forEach(n=>n.hidden=!n.hidden);
 }
 if(btn.matches('.copy'))copy(btn,wrap.querySelector('pre:not([hidden])').textContent);
 if(btn.matches('.signature'))copy(btn,btn.closest('.sig').querySelector('code').textContent);
};
function draw(){
 if(finder.open)finder.close();menu(false);
 const [b,s='start',hash]=location.hash.slice(1).split('/');
 let k=Object.hasOwn(byBranch,b)?b+'/'+s:'main/start';
 if(!pages[k])k=b+'/start';
 if(route!==k){
 const changed=branch!==pages[k].b;
 route=k;page=pages[k];branch=page.b;
 document.title=page.t+' · '+branch+' · LiquidGlassCPP';
 nav(changed);
 if(page.h)guide();else article.innerHTML=k.endsWith('/api')?catalog():reference();
 if(page.kind||page.m)article.insertAdjacentHTML('beforeend','<p class="source-footer"><a target="_blank" rel="noopener" href="'+source()+'">'+icon('external')+' View source on GitHub</a></p>');
 contents();setupFilter();
 $('#content').focus({preventScroll:true});
 }
 $('.sig.active')?.classList.remove('active');
 const el=hash?document.getElementById(hash):null;
 if(el&&article.contains(el)){
 if(el.closest('[hidden]')&&$('.filter input')){$('.filter input').value='';$('.filter input').oninput()}
 if(el.matches('.sig'))el.classList.add('active');
 el.scrollIntoView({block:'start'});
 }else window.scrollTo(0,0);
 tocScroll();
}
window.addEventListener('hashchange',draw);document.addEventListener('click',ev=>{
 const a=ev.target.closest('a[href^="#"]');if(!a||ev.metaKey||ev.ctrlKey)return;
 if(a.matches('.skip')){ev.preventDefault();$('#content').focus();return}
 if(a.hash===location.hash){ev.preventDefault();draw()}
});

const normalize=s=>s.toLowerCase().replace(/[^\p{L}\p{N}+#]+/gu,' ').trim();
const terms=s=>normalize(s).split(/\s+/).filter(Boolean);
let index,globalScope=false,active=0,hits=[];
function makeIndex(){
 const index=[];
 for(const k of titles){
 const p=pages[k],t=normalize(p.t),a=normalize(p.a+' '+p.n+' '+p.g),x=p.x||p.d||'';
 const base=t+' '+a;const content=normalize(x);
 const mem=(p.m||[]).map((m,i)=>[normalize(m[1]),normalize(m.slice(2,4).join(' ')),i]);
 index.push({k,p,t,a,x,base,content,mem});
 }
 return index;
}
function find(q){
 const words=terms(q),phrase=words.join(' ');
 if(!words.length)return ['start','project','controls','api','branches','troubleshooting'].map(slug=>({key:branch+'/'+slug}));
 index??=makeIndex();
 let matches=[];
 for(const {k,p,t,a,x,base,content,mem} of index){
 if(!globalScope&&p.b!==branch)continue;
 const missing=words.filter(w=>!base.includes(w));
 const primary=t.replace(/^lg (ios )?/,'');
 let score=words.reduce((s,w)=>s+(t.includes(w)?28:a.includes(w)?12:0),0);
 score+=t===phrase||primary===phrase?180:t.endsWith(' '+phrase)?118:t.includes(phrase)?68:a.includes(phrase)?42:0;
 score+=(p.b===branch?6:0)+(p.h?10:0)+(k.includes('notes-')?-12:0)+(k.includes('/lg-')?7:0);
 if(!missing.length||missing.every(w=>content.includes(w))){
 matches.push({key:k,score:score+(content.includes(phrase)?8:0),text:x});
 }
 if(!missing.length&&p.kind)continue;
 let best=0,member;
 for(const [n,s,i] of mem){
 if(!missing.every(w=>n.includes(w)||s.includes(w)))continue;
 let rank=words.includes(n)?102:words.some(w=>n.startsWith(w))?71:words.some(w=>n.includes(w))?45:0;
 if(!rank&&p.kind)continue;
 rank+=words.some(w=>w===primary)?50:0;
 if(p.m[i][0]==='Inherited members')rank-=5;
 if(!p.kind&&rank>0){matches.push({key:k+'/'+memberId(p.m[i],i),score:score+rank,text:p.m[i][2],member:p.m[i][1]});continue}
 if(rank>best){best=rank;member=i}
 }
 if(member!==undefined){const m=p.m[member];matches.push({key:k+'/'+memberId(m,member),score:score+best,text:m[2],member:m[1]})}
 }
 return matches.sort((a,b)=>b.score-a.score);
}
function mark(str,q,excerpt=false){
 const words=terms(q).slice(0,10).map(w=>w.replaceAll('+','\\+'));if(!words.length)return e(str);
 const re=new RegExp('('+words.join('|')+')','gi');
 if(excerpt&&str.length>105){const p=Math.max(0,str.search(re)-28);str=(p?'…':'')+str.slice(p,p+155)}
 return str.split(re).map((s,i)=>i%2===1?'<mark>'+e(s)+'</mark>':e(s)).join('');
}
function renderResults(){
 const q=query.value.trim(),matches=find(q);
 hits=matches.slice(0,80);active=0;
 $('#here').textContent=branch+' only';$('#here').setAttribute('aria-pressed',!globalScope);$('#all').setAttribute('aria-pressed',globalScope);
 $('#total').textContent=q?(matches.length>80?'Top 80 of ':'')+matches.length+' matches':'';
 results.innerHTML=(q?'':'<h4>Start here</h4>')+hits.map(({key,text,member},i)=>{
 const k=key.split('/').slice(0,2).join('/'),p=pages[k];
 const title=member?(p.kind?p.t+' → '+member:member):p.t;
 return '<a class="result '+(i?'':'active')+'" data-i="'+i+'" href="#'+key+'">'+icon(p.kind||member?'code':groupIcon(p.g))+'<div><strong>'+mark(title,q)+'</strong><small>'+mark(text||p.x||p.d||p.a,q,true)+'</small></div><em>'+p.b+'</em></a>';
 }).join('')||'<p>No matches in '+(globalScope?'any branch':branch)+'. Try a shorter name'+(globalScope?'.':' or select All branches.')+'</p>';
 results.scrollTop=0;
}
function openSearch(){globalScope=false;query.value='';renderResults();finder.showModal();query.focus()}
function selectResult(i,scroll){
 if(!hits.length)return;
 results.querySelector('.active')?.classList.remove('active');
 active=(i+hits.length)%hits.length;
 const result=results.querySelector('[data-i="'+active+'"]');result.classList.add('active');
 if(scroll)result.scrollIntoView({block:'nearest'});
}
$('#search').onclick=openSearch;$('#esc').onclick=()=>finder.close();query.oninput=renderResults;
$('#here').onclick=$('#all').onclick=ev=>{globalScope=ev.currentTarget.id==='all';renderResults();query.focus()};
results.onpointermove=ev=>{const a=ev.target.closest('.result');if(a&&+a.dataset.i!==active)selectResult(+a.dataset.i,false)};
results.onclick=ev=>{if(ev.target.closest('a'))finder.close()};
finder.onclick=ev=>{
 if(ev.target!==finder)return;
 const box=finder.getBoundingClientRect();
 if(ev.clientX<box.left||ev.clientX>box.right||ev.clientY<box.top||ev.clientY>box.bottom)finder.close();
};
document.addEventListener('keydown',ev=>{
 const key=ev.key;
 if((ev.metaKey||ev.ctrlKey)&&key.toLowerCase()==='k'){ev.preventDefault();if(finder.open)finder.close();else openSearch();return}
 if(finder.open){
 if(['ArrowDown','ArrowUp'].includes(key)){ev.preventDefault();selectResult(active+(key==='ArrowDown'?1:-1),true)}
 if(key==='Enter'&&ev.target===query&&hits[active]){ev.preventDefault();results.querySelector('.result.active')?.click()}
 return;
 }
 if(key==='Escape'&&mobile){menu(false);$('#menu').focus()}
 if(key==='/'&&!ev.ctrlKey&&!ev.metaKey&&!ev.target.closest('input,textarea,[contenteditable]')){ev.preventDefault();openSearch()}
});
draw();
})();
