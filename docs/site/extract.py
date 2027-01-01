import os,json,re,subprocess,sys,pathlib,functools
from clang import cindex as c
from pathlib import Path
c.Config.set_library_file('/Library/Developer/CommandLineTools/usr/lib/libclang.dylib')
c.Config.set_compatibility_check(False)
idx=c.Index.create()
def sdk(which):
 return subprocess.check_output(['xcrun','--sdk',which,'--show-sdk-path'],text=True).strip()
branch=sys.argv[1];root=Path(os.environ[{'main':'M','ios':'I','web':'W','uikit':'I'}[branch]])
src=root/'src'
ios=branch=='uikit'
sysroot=sdk('iphonesimulator' if ios else 'macosx')
config=['-xc++','-std=c++20','-isysroot',sysroot,'-I'+str(src),'-isystem',sdk('macosx')+'/usr/include/c++/v1','-resource-dir','/Library/Developer/CommandLineTools/usr/lib/clang/21','-Wno-everything']
if ios:config+=['-xobjective-c++','-target','arm64-apple-ios27.0-simulator','-fobjc-arc','-fblocks']
code='#include "glass_app.hpp"\n'+('#include "ios_native.hpp"\n#include "platform_ios.hpp"\n' if ios else '')
tu=idx.parse('scan.cpp',args=config,unsaved_files=[('scan.cpp',code)],options=c.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES)
errors=[str(d) for d in tu.diagnostics if d.severity>=3]
if errors: print('diagnostics',len(errors),errors[:3])
@functools.lru_cache(None)
def get(p):return Path(p).read_bytes()
@functools.lru_cache(None)
def lines(p):return get(p).decode().splitlines()
def desc(p,lineno):
 a=lines(p)
 j=lineno-2;comments=[]
 while j>=0 and a[j].strip().startswith('//') and len(comments)<4:
  comments.insert(0,a[j].strip().lstrip('/').strip());j-=1
 d=' '.join(comments)
 if d.startswith('---') or len(d)>510 or d.endswith(':'):return ''
 return d
def norm(s):return re.sub(r'\s+',' ',s).strip().strip(';')
def kind(n):
 try:return n.kind.name
 except:return ''
def public(n):return n.access_specifier not in [c.AccessSpecifier.PRIVATE,c.AccessSpecifier.PROTECTED]
def row(n,scope):
 a=n.extent.start;b=n.extent.end
 p=str(n.location.file)
 s=get(p)[a.offset:b.offset].decode(errors='replace')
 k=kind(n)
 if k in ['CXX_METHOD','CONSTRUCTOR','FUNCTION_DECL','FUNCTION_TEMPLATE','DESTRUCTOR','CONVERSION_FUNCTION']:
  s=re.split(r'\)\s*(?:const\s*)?(?:override\s*)?\{',s)[0] if False else s
  s=re.sub(r'\s*=\s*\[[^\]]*\].*','',s,flags=re.S) if '[](' in s and k!='CXX_METHOD' else s
  s=re.split(r'(?<=\))\s*:\s*(?!:)',s)[0]
  s=re.sub(r'(?<=\))(\s*(?:const|override|noexcept|final|\s)*?)\s*\{.*',r'\1',s,flags=re.S)
  s=re.sub(r'^(inline |virtual )+','',s)
 elif k=='FIELD_DECL' and n.spelling not in s: s=n.type.spelling+' '+n.spelling
 if len(s)>550 or '\n#' in s: s=n.displayname
 sig=norm(s)
 if k in ('FIELD_DECL','VAR_DECL') and not re.search(r'\b'+re.escape(n.spelling)+r'\b',re.split(r'[=;]',sig)[0]):sig=n.type.spelling+' '+n.spelling
 if k in ('FIELD_DECL','VAR_DECL') and ',' in sig:
  # libclang reports a shared extent for comma-separated fields.
  if re.search(r',\s*'+re.escape(n.spelling)+r'\b',sig): sig=n.type.spelling+' '+sig[sig.rfind(n.spelling):]
 end=lines(p)[b.line-1]
 cm=desc(p,a.line) or (end.split('//',1)[1].strip() if '//' in end and a.line==b.line else '')
 return dict(n=n.spelling,s=sig,d=cm,l=n.location.line,k=k,p=Path(p).name)
records={}; funcs={}
def visit(node,scope=''):
 for sub in node.get_children():
  if not sub.location.file or not str(sub.location.file).startswith(str(src)+'/'):continue
  p=Path(str(sub.location.file)).name
  k=kind(sub);name=sub.spelling
  if not name or not public(sub):continue
  key=(scope+'::' if scope else '')+name
  if k=='NAMESPACE':
   if name in ['lg','ios','native','macos','platform','services','symbols','detail','internal']:visit(sub,key)
   continue
  if ios and p not in ('ios_native.hpp','platform_ios.hpp'):continue
  if k in ['STRUCT_DECL','CLASS_DECL','CLASS_TEMPLATE','ENUM_DECL'] and sub.is_definition():
   m=[];bases=[]
   for x in sub.get_children():
    if kind(x)=='CXX_BASE_SPECIFIER' and public(x):bases.append(x.type.spelling)
    if kind(x) in ['FIELD_DECL','CXX_METHOD','CONSTRUCTOR','FUNCTION_TEMPLATE','VAR_DECL','ENUM_CONSTANT_DECL','TYPE_ALIAS_DECL','CONVERSION_FUNCTION'] and public(x) and x.spelling and not x.spelling.startswith('operator'):
     r=row(x,key)
     if r['s'] and 'delete' not in r['s'].split('=')[-1]:m.append(r)
   records[key]={'p':p,'l':sub.location.line,'d':desc(str(sub.location.file),sub.extent.start.line),'k':k,'m':m,'b':bases}
   if k!='ENUM_DECL':visit(sub,key)
  elif k in ['FUNCTION_DECL','FUNCTION_TEMPLATE','TYPE_ALIAS_DECL'] and scope in ['lg','lg::ios','lg::ios::native','lg::macos'] and not name.startswith('operator'):
   funcs.setdefault(scope+'|'+p,[]).append(row(sub,scope))
visit(tu.cursor)
print(branch,len(records),sum(len(r['m']) for r in records.values()),sum(map(len,funcs.values())))
Path(branch+'.json').write_text(json.dumps([records,funcs],ensure_ascii=False))

