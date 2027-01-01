from pathlib import Path
from check import program
from components import specs,specimen
import re,os
base=Path(os.environ['O']).resolve()/'examples'
os.chdir(Path(__file__).resolve().parent)
for b in ['main','ios','web']:
 folder=base/b
 folder.mkdir(parents=True,exist_ok=True)
 if b=='web':
  for t,title,markup,event,*args in specs:
   (folder/('lg-'+t+'.html')).write_text(specimen(t,markup,event)[0].replace('src="liquid-glass.js"','src="../../liquid-glass.js"'))
  demo=Path('web-lab.md').read_text().split('~~~html\n')[1].split('\n~~~')[0]
  (folder/'project.html').write_text(demo.replace('src="liquid-glass.js"','src="../../liquid-glass.js"'))
  continue
 doc='\n'.join(Path(b+suffix+'.md').read_text() for suffix in ['','-lab','-more'])
 for page in doc.split('@@')[1:]:
  slug=page.split('|')[1]
  for n,(kind,src) in enumerate(re.findall(r'~~~(app|entry)\n(.*?)\n~~~',page,re.S)):
   filename=slug+('' if not n else '-'+str(n+1))+'.cpp'
   (folder/filename).write_text(program(kind,src))
 cmake=Path('main.md').read_text().split('~~~cmake\n')[1].split('\n~~~')[0].replace('set(GLASS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/LiquidGlassCPP")','''set(GLASS "" CACHE PATH "Path to the library checkout")
set(SAMPLE "project" CACHE STRING "Example file name without extension")
if(NOT EXISTS "${GLASS}/src/glass_app.hpp")
  message(FATAL_ERROR "Set GLASS to a LiquidGlassCPP checkout on the '''+b+''' branch")
endif()''').replace('Reader main.cpp','Reader "${SAMPLE}.cpp"')
 (folder/'CMakeLists.txt').write_text(cmake+'\n')

