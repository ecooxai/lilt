"""Project-owned ES module examples, not upstream WPT cases."""
from html import escape
import re

CASES=[]
def page(name, group, expected, scripts, files=None):
    sources={} if files is None else files.copy()
    markup=[]
    for kind,value in scripts:
        if kind=='file':
            if value not in sources:raise ValueError(value)
            markup.append(f'<script type="module" src="./{value}"></script>')
        elif kind=='module':
            markup.append('<script type="module">'+value+'</script>')
        elif kind=='classic':
            markup.append('<script>'+value+'</script>')
        else:raise ValueError(kind)
    if not all(re.fullmatch(r'(?:[a-z]+/)*[a-z]+\.m?js',key) for key in sources):
        raise ValueError(list(sources))
    preload=''.join(f'<link rel="modulepreload" href="./{escape(key)}">' for key in sources)
    sources['index.html']='''<!doctype html>
<meta charset="utf-8"><title>WAIT</title>
''' + preload + '''
<script>
globalThis.logLines=[];
globalThis.emit=function(value) {
  globalThis.logLines.push(String(value));
  document.title='M:'+globalThis.logLines.join(':');
};
</script>
'''+'\n'.join(markup)
    CASES.append(dict(name=name,group=group,expected='M:'+expected,sources=sources))

def inline(name,group,expected,source,files=None):
    page(name,group,expected,[('module',source)],files)

def external(name,group,expected,source,files=None):
    page(name,group,expected,[('file','entry.js')],{'entry.js':source,**(files or {})})

page('classic-only','control','classic',[('classic',"emit('classic')")])
page('preload-is-not-execution','control','classic',[('classic',"emit('classic')")],
     {'idle.js':"emit('unexpected')"})
inline('inline-strict','execution','true',"emit(this===undefined)")
external('entry-strict','execution','true',"emit(this===undefined)")
page('mjs-extension','execution','42',[('file','main.mjs')],
     {'main.mjs':"import f from './f.mjs'; emit(f(21))",'f.mjs':"export default x=>x*2"})
page('classic-before-module','execution','before:after:module',
     [('classic',"emit('before')"),('module',"emit('module')"),('classic',"emit('after')")])
page('inline-and-entry-order','execution','classic:a:b:c',
     [('module',"emit('a')"),('file','middle.js'),('module',"emit('c')"),('classic',"emit('classic')")],
     {'middle.js':"emit('b')"})
page('module-before-ready','execution','module:ready:loaded',
     [('classic',"document.addEventListener('DOMContentLoaded',()=>emit('ready')); window.addEventListener('load',()=>emit('loaded'))"),
      ('file','app.js')],{'app.js':"emit('module')"})
page('module-scope','execution','private:undefined',
     [('module',"var innerOnly='private'; emit(innerOnly)"),('module',"emit(typeof innerOnly)")])
page('separate-inline-evaluations','execution','run:run',
     [('module',"emit('run')"),('module',"emit('run')")])
page('one-external-evaluation','execution','run',
     [('file','main.js'),('file','main.js')],{'main.js':"emit('run')"})
inline('inline-named','bindings','42',"import {answer} from './leaf.js'; emit(answer)",{'leaf.js':'export const answer=42'})
external('default-and-alias','bindings','42',"import inc,{value as v} from './mod.js'; emit(inc(v))",
         {'mod.js':'export const value=41; export default function inc(n){return n+1}'})
external('namespace','bindings','alpha,beta:42',"import * as ns from './mod.js'; emit(Object.keys(ns)); emit(ns.alpha+ns.beta)",
         {'mod.js':'export const beta=2,alpha=40'})
external('live-update','bindings','1:2',"import {count,increment} from './counter.js'; emit(count); increment(); emit(count)",
         {'counter.js':'export let count=1; export function increment(){count++}'})
external('explicit-reexport','bindings','42',"import {result} from './barrel.js'; emit(result)",
         {'barrel.js':"export {default as result} from './leaf.js'",'leaf.js':'export default 42'})
external('star-not-default','bindings','true:42',"import * as ns from './barrel.js'; emit(!('default' in ns));emit(ns.result)",
         {'barrel.js':"export * from './leaf.js'",'leaf.js':'export default 1; export const result=42'})
external('nested-relative-paths','graph','leaf:middle:42',
         "import {double} from './parts/middle.js'; emit(double)",
         {'parts/middle.js':"import {v} from './leaf.js'; emit('middle'); export const double=v*2",
          'parts/leaf.js':"emit('leaf');export const v=21"})
external('diamond-once','graph','shared:left:right:42',
         "import {a} from './left.js';import {b} from './right.js';emit(a+b)",
         {'left.js':"import n from './shared.js';emit('left');export const a=n",
          'right.js':"import n from './shared.js';emit('right');export const b=n",
          'shared.js':"emit('shared');export default 21"})
external('safe-cycle','graph','42',"import {answer} from './a.js';emit(answer())",
         {'a.js':"import {plus} from './b.js'; export const value=40;export function answer(){return plus()}",
          'b.js':"import {value} from './a.js';export function plus(){return value+2}"})
page('shared-module-map','graph','dep:1:2',
     [('file','first.js'),('module',"import {read} from './shared.js'; emit(read())")],
     {'first.js':"import {read} from './shared.js';emit(read())",
      'shared.js':"emit('dep');let n=0;export function read(){return ++n}"})
external('external-meta','metadata','true',"emit(import.meta.url.endsWith('/entry.js'))")
inline('inline-meta','metadata','true',"emit(import.meta.url.endsWith('/index.html'))")
external('nested-meta','metadata','true',"import u from './parts/leaf.js';emit(u.endsWith('/parts/leaf.js'))",
         {'parts/leaf.js':"export default import.meta.url"})
inline('microtask','async','sync:task',"Promise.resolve().then(()=>emit('task'));emit('sync')")
external('top-level-await','async','42',"const n=await Promise.resolve(42);emit(n)")
external('dependency-await','async','first:42',"import n from './dep.js';emit(n)",
         {'dep.js':"await Promise.resolve();emit('first');export default 42"})
inline('dynamic-import','async','42',"import('./dep.js').then(m=>emit(m.default))",{'dep.js':'export default 42'})
external('dynamic-shares-static','async','once:true',
         "import * as original from './dep.js';const again=await import('./dep.js');emit(original===again)",
         {'dep.js':"emit('once');export const n=1"})
assert len({x['name'] for x in CASES})==len(CASES)
