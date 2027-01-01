from pathlib import Path
import re,os,subprocess,textwrap,sys
def program(k,s):
 if k=='entry':return s
 return '#include "glass_app.hpp"\n\nint main() {\n'+('    lg::GlassApp app;\n' if k=='app' else '')+textwrap.indent(s,'    ')+('\n    return lg::runPlatformApp(app);' if k=='app' else '')+'\n}\n'
if __name__=='__main__':
 b=sys.argv[1];root=Path(os.environ[{'main':'M','ios':'I','web':'W'}[b]])
 t='\n'.join(p.read_text() for p in Path('.').glob(b+'*.md'))
 scans=['#include "glass_app.hpp"'];n=0
 for k,s in re.findall(r'~~~(app|entry|cpp)\n(.*?)\n~~~',t,re.S):
  n+=1;piece=program(k,s).replace('int main()',f'int part{n}()')
  scans.append(piece)
 Path(b+'-verify.cpp').write_text('\n'.join(scans));print(n,'examples')
 subprocess.run(['/usr/bin/clang++','-std=c++20','-Wall','-Wno-unused-variable','-Wno-return-type','-I'+str(root/'src'),'-fsyntax-only',b+'-verify.cpp'],check=True)

