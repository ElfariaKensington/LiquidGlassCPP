from pathlib import Path
from html import escape as esc,unescape
import os,json,re,shutil,collections,textwrap,sys
from markdown_it import MarkdownIt
from pygments import highlight
from pygments.lexers import get_lexer_by_name
from pygments.formatters import HtmlFormatter
from check import program
from glossary import describe
from components import specs,specimen,detail

here=Path(__file__).resolve().parent
os.chdir(here)
out=Path(os.environ.get('O',here.parent/'site')).resolve()
out.mkdir(exist_ok=True,parents=True)
bundle=Path(os.environ.get('BUNDLE',here.parent/'liquid-glass.js'))
roots={k:Path(os.environ[v]) if v in os.environ else here/'snapshots'/k for k,v in [('main','M'),('ios','I'),('web','W')]}
revs={'main':os.environ.get('MAIN_REV','d6f1df4'),'ios':os.environ.get('IOS_REV','5a5243c'),'web':os.environ.get('WEB_REV','8a51bf2')}
repo='https://github.com/ElfariaKensington/LiquidGlassCPP'
pages={}; api={}; site={}
def compact(a):return json.dumps(a,ensure_ascii=False,separators=(',',':')).replace('</','<\\/')
def plain(html):
 return ' '.join(unescape(re.sub('<[^>]+>',' ',html)).split())
def link(k):return 'api-'+k.removeprefix('lg::').replace('::','-').lower()
def add(b,g,u,title,nav,tags,**more):
 k=b+'/'+u
 assert k not in pages,k
 pages[k]={'b':b,'g':g,'t':title,'n':nav,'a':tags,**more}
 return pages[k]
fmt=HtmlFormatter(nowrap=True)
def fence(tokens,i,opt,env):
 t=tokens[i]; lang=t.info.strip();src=t.content.rstrip()
 display={'entry':'C++ · main.cpp','cpp':'C++','app':'C++','cmake':'CMakeLists.txt','sh':'Shell','powershell':'PowerShell','html':'HTML','js':'JavaScript','objective-c++':'Objective-C++'}
 try:lexer=get_lexer_by_name({'entry':'cpp','app':'cpp','objective-c++':'objective-c++'}.get(lang,lang))
 except Exception:lexer=get_lexer_by_name('text')
 def code(s,hide=''):return '<pre tabindex="0"'+hide+'><code>'+highlight(s,lexer,fmt).rstrip()+'</code></pre>'
 head='<div class="example"><div class="codebar"><span>'+esc(display.get(lang,lang.upper() or "Plain text"))+'</span>'
 if lang=='app':head+='<button class="expand" type="button" aria-pressed="false">Full program</button>'
 return head+'<button type="button" class="copy">Copy</button></div>'+code(src)+(code(program(lang,src),' hidden') if lang=='app' else '')+'</div>'
md=MarkdownIt('commonmark',{'html':False}).enable('table')
md.renderer.rules['fence']=fence
def article(b,meta,raw,**extra):
 g,u,title,nav,tags=meta
 raw=raw.strip()
 if b=='web' and u=='project':extra.update(live=raw.split('~~~html\n')[1].split('\n~~~')[0],height=212)
 if '@@DEMO@@' in raw:raw=raw.replace('@@DEMO@@',demo('surface',extra))
 if '@@CATALOG@@' in raw:
  raw=raw.replace('@@CATALOG@@','| HTML tag | Purpose |\n| --- | --- |\n'+'\n'.join('| [`lg-'+t+'`](#web/lg-'+t+') | '+purpose+' |' for t,name,markup,ev,purpose,*_ in specs))
 rendered=md.render(raw)
 rendered=rendered.replace('<p>@@LIVE@@</p>','<div id="live"></div>').replace('<table>','<div class="tablewrap"><table>').replace('</table>','</table></div>')
 rendered=rendered.replace('<p>@@DOWNLOAD@@</p>','<button class="download" type="button">Download liquid-glass.js</button>')
 ix=plain(re.sub('<pre tabindex="0" hidden>.*?</pre>','',rendered,flags=re.S))
 add(b,g,u,title,nav,tags,h=rendered,x=ix,**extra)
def demo(tag,extra):
 row=next(r for r in specs if r[0]==tag)
 code,height=specimen(tag,*row[2:4])
 extra.update(live=code,height=height)
 return '@@LIVE@@\n\nSave this as `index.html` next to `liquid-glass.js`. The example uses only local files.\n\n@@DOWNLOAD@@\n\n~~~html\n'+code+'\n~~~'
def section(b,doc):
 for p in re.split(r'(?m)^@@(?=[^@\n]*\|)',doc)[1:]:
  meta,raw=p.split('\n',1)
  article(b,meta.split('|'),raw)
def web():
 for i,(t,title,markup,event,purpose,usage,classes) in enumerate(specs):
  g='HTML · Basics' if i<10 else 'HTML · Input' if i<17 else 'HTML · Navigation' if i<22 else 'HTML · Data' if i<24 else 'HTML · Panels'
  extra={'src':'web/elements.js'}
  raw=purpose+'\n\n## Try it\n'+usage+'\n\n'+demo(t,extra)+'\n\n## Values & events\n'+detail(t)+'\n\n'
  if t in ['button','glass']:raw+='Adjust the [material](#web/material) to change the rim and glass. Add `prism` for stronger color separation or `matte` to disable highlights.\n\n'
  if t=='surface':raw+='Choose `platform="desktop"` or `platform="ios"`, `theme="light"`, `"dark"` or `"auto"`, and a `backdrop` of `mesh`, `sunset`, `grid` or `plain`. Use `src` for a PNG. See [custom backdrops](#web/images).\n\n'
  raw+='## C++ reference\nThe web adapter uses '+ ' and '.join(f'[`lg::{k}`](#web/{link("lg::"+k)})' for k in classes.split())+'. The HTML interface exposes a subset of the C++ options.\n\n[Layout](#web/layout) · [Event patterns](#web/events) · [All components](#web/controls)'
  article('web',[g,'lg-'+t,'lg-'+t,title,'html tag '+title+' '+event+' '+classes],raw,**extra)
def native():
 h=(roots['ios']/'src/ios_native.hpp').read_text()
 text=(roots['ios']/'IOS.md').read_text().split('### Native conversions')[1].split('## Boundaries')[0].strip()
 text="Use these adapters to create UIKit objects in an Objective-C++ file. Include `ios_native.hpp`, use the `lg::ios::native` namespace and build with the matching iOS SDK. To host a complete C++ screen, see [makeView](#ios/uikit).\n\n## Choose a conversion\n"+text
 for num,section in [(109,'Glass and symbols'),(157,'Buttons and values'),(340,'Menus and actions'),(503,'Bars and navigation'),(691,'Search and scrolling'),(729,'Alerts and sheets')]:
  text+='\n\n## '+section+'\n'
  start=num-1; end={109:157,157:340,340:503,503:691,691:729,729:10000}[num]-1
  part='\n'.join(h.splitlines()[start:end]); signatures=re.findall(r'(?ms)^(?:inline |(?=UIPageControlProgress\*))([^\n]+?\(.*?\))\s*(?:\{|;)',part)
  text+='\n~~~objective-c++\n'+'\n\n'.join(' '.join(s.split())+';' for s in signatures)+'\n~~~\n'
 article('ios',['UIKit','native','UIKit adapter reference','Native adapters','native ObjC++ Swift UIKit UIControl'],text,src='src/ios_native.hpp')
def deep(b):
 root=roots[b]
 d=(root/'CUSTOMIZATION.md').read_text()
 topics={'Event-driven windows':('window','Drag stretch & scheduling'),'Images and live frames':('pixels','Live frame pipeline'),'Forms, scrolling and windows':('forms','Windows & forms'),'Sharing layout, input and styles':('views','ViewHost & bindings'),'Glass identity and motion':('motion','Glass transitions'),'Shared styles and custom content':('styles','Custom painters'),'Input and animation':('input','Animation timing'),'Application appearance':('appearance','Application appearance'),'Embedded Metal overlays':('metal','Metal overlays')}
 parts=re.split('(?m)^## ',d)[1:]
 for p in parts:
  title,body=p.split('\n',1)
  if title not in topics:continue
  slug,nav=topics[title]
  if b!='main' and slug in ['forms','metal','appearance']:continue
  if b=='web' and slug in ['pixels']:continue
  body=re.sub(r'\]\(([^):\s]+)\)',lambda m:']('+repo+'/blob/'+b+'/'+m[1]+')',body)
  body=re.sub(r'(?m)^### ','## ',body)
  intro='These source notes cover the C++ API on `'+b+'`. '+('In a browser, use these patterns with a [C++ canvas target](#web/canvas). ' if b=='web' else '')+'See [the starter](#'+b+'/starter) for a complete app.'
  article(b,['In depth','notes-'+slug,title,nav,'customization '+nav],intro+'\n\n## How it works\n'+body,src='CUSTOMIZATION.md')
def guides(b):
 for file in [b+'.md',b+'-lab.md','compare.md',b+'-more.md']:
  if Path(file).is_file():section(b,Path(file).read_text())
 if b=='ios':native()
 if b=='web':web()
 starter=(roots[b]/'examples/starter.cpp').read_text().strip()
 article(b,['Reference','starter','Complete C++ starter','C++ starter','reading list standalone full source'],f'''This is `examples/starter.cpp` from `{b}`. It preloads optional artwork, caches a label and updates the saved count after a click.

## Run it
'''+{'main':'Follow [the quickstart](#main/start) to compile the starter. Pass a PNG path as the first argument when launching the executable to change its backdrop.','ios':'Use this desktop entry point to learn how a retained layer works. For a phone layout, follow [the iOS quickstart](#ios/start) and [device setup](#ios/build).','web':'Build the [C++ canvas target](#web/canvas). For an HTML page with custom elements use [the web quickstart](#web/start).'}[b]+'''

## Source
~~~entry
'''+starter+'''
~~~

## Trace the update
1. The image request starts before drawing. When a handle is available the layer draws the artwork.
2. The layer reads `saved` and records drawing commands.
3. The button updates the count and invalidates the label. The next frame rebuilds that layer.
''',src='examples/starter.cpp')
 deep(b)


def clean(s):
 return re.sub('[-=]{4,}','',s).replace('; ','. ').strip(' -')
def members(rows,sub={}):
 result=[]
 for r in rows:
  sig=r['s']
  for k,v in sub.items():sig=re.sub(r'\b'+k+r'\b',v,sig)
  desc=clean(r['d'])
  if sig.count('(')!=sig.count(')') or sig.count('{')!=sig.count('}'):sig=r['n']
  kind={'FIELD_DECL':'Properties','VAR_DECL':'Constants','TYPE_ALIAS_DECL':'Type aliases','ENUM_CONSTANT_DECL':'Values','CONSTRUCTOR':'Constructors'}.get(r['k'],'Methods')
  result.append([kind,r['n'],sig,desc,r['p'],r['l']])
 return result
def group(r,k):
 p=r['p']
 if '::ios::' in k:return 'Mobile controls'
 if p=='platform.hpp':return 'Platform & services'
 if p in ['glass_app.hpp','animation.hpp','math_types.hpp','timeline.hpp','selection.hpp','view_elements.inl','elements.hpp','layout_elements.inl']:return 'App & layout'
 if p in ['customization.hpp','appearance.hpp','glass_params.hpp','glass_group.inl']:return 'Materials & style'
 if p in ['renderer.hpp','async_images.hpp','image.hpp']:return 'Drawing & images'
 if any(j in p for j in ['menu','bar','tab.','tab_','popup','popover','presentation','alert']):return 'Navigation & panels'
 return 'Controls & data'
def api_pages(b):
 a,f=json.loads(Path(b+'.json').read_text())
 def keep(k):return '::detail::' not in k and '::internal::' not in k and not k.endswith('GPU')
 api[b]={}
 for name,r in a.items():
  if not keep(name):continue
  path=b+'/'+link(name); api[b][name]=path
  rows=members(r['m']);ancestor=name;bases=[];seen={name}
  while a[ancestor]['b']:
   base=a[ancestor]['b'][0];short=base.split('<')[0];ns=ancestor.rsplit('::',1)[0]
   if short=='SearchField':short='lg::BasicTextField'
   parent=next((s for s in [short,ns+'::'+short,'lg::'+short] if s in a and s not in seen),None)
   if not parent:break
   seen.add(parent)
   if keep(parent):bases.append(parent)
   sub={}
   if 'ValueControl<' in base:
    D,T,C=base.split('<')[1].rstrip('>').split(', ')
    sub={'D':D,'T':T,'Config':C}
   own={v[1] for v in rows}
   for m in members(a[parent]['m'],sub):
    if m[1] not in own and m[0]!='Constructors':
     m[0]='Inherited members';rows.append(m)
   ancestor=parent
  aliases='TextField SearchField SecureTextField' if name=='lg::BasicTextField' else 'Renderer' if name=='lg::MetalRenderer' else 'MultilineTextField' if name=='lg::TextArea' else ''
  kind={'ENUM_DECL':'Enum','CLASS_DECL':'Class','CLASS_TEMPLATE':'Template','STRUCT_DECL':'Struct'}[r['k']]
  add(b,'C++ API',link(name),name,'',aliases+' '+r['p'],c=group(r,name),kind=kind,d=clean(describe(name,r)),src='src/'+r['p']+'#L'+str(r['l']),m=rows,base=bases)
 for key,functions in f.items():
  ns,file=key.split('|')
  for m in members(functions):
   m[0]=ns+' · '+file
   site.setdefault(b,[]).append(m)
 add(b,'Reference','functions','Functions & aliases','Functions & aliases','namespace free functions type aliases',m=sorted(site[b],key=lambda x:x[0]),d='Choose a declaration to jump to its source line. Signatures are grouped by namespace and file. Backend-specific names reflect the desktop header scan.')
 add(b,'Reference','api','C++ API index','C++ API index','types classes properties declarations structures reference',d='Browse the types declared through glass_app.hpp. Search for a type or filter the list by header name. '+{'main':'Use the control finder to check which types GlassApp can manage.','ios':'The lg::ios namespace contains the mobile additions. UIKit conversions have a separate reference.','web':'These are C++ declarations. HTML tags appear in the component catalog. OS-specific services still need a compatible platform backend.'}[b])
def write():
 for b in roots:guides(b);api_pages(b)
 for k,v in pages.items():
  if v.get('h'):
   for ref in re.findall('href="#([^"]+)"',v['h']):
    assert ref in pages,(k,ref)
 for b in roots:
  print(b,len(api[b]),'types',len([p for p in pages.values() if p['b']==b and p['n']]),'chapters')
 print('Total',len(pages),'pages,',sum(len(v.get('x','').split()) for v in pages.values()),'words with examples')
 data='window.manual='+compact({'pages':pages,'api':api,'revs':revs,'repo':repo})+';'
 (out/'data.js').write_text(data)
 if not Path('index.html').exists():return
 for file in ['index.html','app.js','styles.css','README.md']:
  if Path(file).is_file():shutil.copyfile(file,out/file)
 if bundle.resolve()!=(out/'liquid-glass.js').resolve():shutil.copyfile(bundle,out/'liquid-glass.js')
 if not os.environ.get('NO_SINGLEFILE'):
  html=Path('index.html').read_text().replace('<link rel="stylesheet" href="styles.css">','<style>'+Path('styles.css').read_text()+'</style>').replace('<script src="data.js"></script>','<script>'+data+'window.embeddedLG='+compact(bundle.read_text())+';</script>').replace('<script src="app.js"></script>','<script>'+Path('app.js').read_text()+'</script>')
  (out.parent/(out.name+'.html')).write_text(html)
if __name__=='__main__':write()

