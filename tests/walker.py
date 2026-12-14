"""Synthetic local control cases for traversal; these are not WPT tests."""
from pathlib import Path
import subprocess,tempfile,time
SETUP="""
const d=document, N=NodeFilter, root=d.createElement('article'), a=d.createElement('aside'), b=d.createElement('b'),
  c=d.createElement('code'), k=d.createElement('i'), m=d.createComment('stop'), t=d.createTextNode('word');
root.append(a,m,k); a.append(b,c); b.appendChild(t);
const filter = n => n===a?N.FILTER_SKIP:n===b?N.FILTER_REJECT:N.FILTER_ACCEPT;
const walk = (mask,fn) => d.createTreeWalker(root,mask,fn);
const iter = (mask,fn) => d.createNodeIterator(root,mask,fn);
function eq(x,y){if(x!==y)throw new Error('mismatch')}
function seq(w,nodes,op='nextNode'){for(let n of nodes)eq(w[op](),n)}
function throws(f,name='TypeError'){try{f()}catch(err){eq(err.name,name);return}throw 'missing exception'}
"""
CASES={
'constants':"""eq(N.SHOW_ALL,4294967295);eq(N.FILTER_ACCEPT,1);eq(N.FILTER_REJECT,2);eq(N.FILTER_SKIP,3);
  eq(N.SHOW_ELEMENT,1);eq(N.SHOW_TEXT,4);eq(N.SHOW_DOCUMENT_FRAGMENT,1024);eq(N.SHOW_COMMENT,128);
  N.FILTER_SKIP=8;eq(N.FILTER_SKIP,3);""",
'interface':"""const w=walk();eq(w.root,root);eq(w.currentNode,root);eq(w.whatToShow,N.SHOW_ALL);eq(w.filter,null);
  eq(w instanceof TreeWalker,true);eq(iter() instanceof NodeIterator,true);
  eq(Object.prototype.toString.call(w),'[object TreeWalker]');throws(()=>new NodeIterator());throws(()=>new TreeWalker());""",
'forward':"""const w=walk();seq(w,[a,b,t,c,m,k,null]);eq(w.currentNode,k);""",
'reverse':"""const w=walk();w.currentNode=k;seq(w,[m,c,t,b,a,root,null],'previousNode');eq(w.currentNode,root);""",
'filter promotion':"""let w=walk(N.SHOW_ALL,filter);eq(w.filter,filter);seq(w,[c,m,k,null]);seq(w,[m,c,root,null],'previousNode');""",
'sides':"""let w=walk(1,filter);eq(w.firstChild(),c);eq(w.nextSibling(),k);eq(w.previousSibling(),c);
  eq(w.previousSibling(),null);eq(w.parentNode(),root);eq(w.lastChild(),k);eq(w.lastChild(),null);eq(w.currentNode,k);""",
'actual sibling boundary':"""let w=walk(1);w.currentNode=b;eq(w.nextSibling(),c);eq(w.nextSibling(),null);eq(w.parentNode(),a);
  eq(w.nextSibling(),k);eq(w.parentNode(),root);eq(w.nextSibling(),null);""",
'object receiver and mask':"""let seen=[];const f={acceptNode(node){eq(this,f);seen.push(node);return 1}};
  const w=walk(N.SHOW_COMMENT|N.SHOW_TEXT,f);seq(w,[t,m,null]);eq(seen.length,2);eq(seen[0],t);eq(seen[1],m);""",
'iterator root':"""const i=iter();eq(i.referenceNode,root);eq(i.pointerBeforeReferenceNode,true);eq(i.previousNode(),null);
  eq(i.nextNode(),root);eq(i.pointerBeforeReferenceNode,false);eq(i.previousNode(),root);eq(i.nextNode(),root);
  i.detach();seq(i,[a,b,t,c,m,k,null]);seq(i,[k,m,c,t,b,a,root,null],'previousNode');""",
'reject in iterator':"""const i=iter(-1,filter);seq(i,[root,t,c,m,k,null]);""",
'well-branded':"""throws(()=>d.createTreeWalker(null));throws(()=>d.createNodeIterator({}));throws(()=>iter(1,9));
  throws(()=>walk().nextNode.call(iter()));throws(()=>{walk().currentNode=null});
  throws(()=>iter().detach.call(walk()));throws(()=>walk(1,{}).nextNode());""",
'error restore':"""const mark=new Error('sentinel');let once=true;
  const w=walk(1,()=>{if(once){once=false;throw mark}return 1});try{w.nextNode()}catch(e){eq(e,mark)}
  eq(w.currentNode,root);eq(w.nextNode(),a);""",
'reentry':"""let w=walk(1,()=>{throws(()=>w.nextNode(),'InvalidStateError');return 1});
  eq(w.nextNode(),a);eq(w.nextNode(),b);""",
'iterator removal':"""const i=iter();seq(i,[root,a,b,t]);a.remove();eq(i.referenceNode,root);eq(i.pointerBeforeReferenceNode,false);eq(i.nextNode(),m);""",
'iterator removal before':"""const i=iter();seq(i,[root,a,b,t]);eq(i.previousNode(),t);a.remove();
  eq(i.referenceNode,m);eq(i.pointerBeforeReferenceNode,true);eq(i.nextNode(),m);""",
'iterator end removal':"""const i=iter();seq(i,[root,a,b,t,c,m,k]);i.previousNode();k.remove();eq(i.referenceNode,m);
  eq(i.pointerBeforeReferenceNode,false);eq(i.nextNode(),null);""",
'removed during acceptance':"""const i=iter(1,n=>{if(n===b){eq(i.referenceNode,a);b.remove();}return 1;});
  seq(i,[root,a,b]);eq(i.referenceNode,a);eq(i.pointerBeforeReferenceNode,false);eq(i.nextNode(),c);""",
'removed during rejection':"""const i=iter(1,n=>{if(n===b){b.remove();return 2;}return 1;});
  seq(i,[root,a,c,k,null]);""",
'backward removal without successor':"""const u=d.createElement('u');k.appendChild(u);
  let flip=false;const i=iter(1,n=>{if(n===u&&flip)k.remove();return 1;});
  seq(i,[root,a,b,c,k,u]);flip=true;eq(i.previousNode(),u);eq(i.referenceNode,m);
  eq(i.pointerBeforeReferenceNode,false);eq(i.previousNode(),c);""",
'backward removal with successor':"""let flip=false;
  const i=iter(1,n=>{if(n===b&&flip)a.remove();return 1;});
  seq(i,[root,a,b]);flip=true;eq(i.previousNode(),b);eq(i.referenceNode,m);
  eq(i.pointerBeforeReferenceNode,true);eq(i.nextNode(),k);""",
'throw during removal':"""const mark=new Error('stop');const i=iter(1,n=>{
    if(n===b){a.remove();throw mark;}return 1});
  seq(i,[root,a]);let seen=false;try{i.nextNode()}catch(e){eq(e,mark);seen=true}
  eq(seen,true);eq(i.referenceNode,root);eq(i.nextNode(),k);""",
'live edits':"""const w=walk(1);eq(w.nextNode(),a);const n=d.createElement('abbr');a.insertBefore(n,b);seq(w,[n,b,c,k,null]);
  const i=iter();seq(i,[root,a]);root.replaceChildren(c);eq(i.nextNode(),c);""",
'fragment root':"""const r=d.createDocumentFragment();r.appendChild(root);
  const w=d.createTreeWalker(r,1);eq(w.nextNode(),root);eq(w.parentNode(),null);
  const i=d.createNodeIterator(r,N.SHOW_DOCUMENT_FRAGMENT);seq(i,[r,null]);""",
'inert and shadow separation':"""const el=d.createElement('div');el.appendChild(root);
  const r=el.attachShadow({mode:'open'}),s=d.createElement('u');r.appendChild(s);
  const w=d.createTreeWalker(el,1);seq(w,[root,a,b,c,k,null]);seq(d.createTreeWalker(r,1),[s,null]);""",
'live document and text':"""const i=d.createNodeIterator(d,N.SHOW_DOCUMENT);seq(i,[d,null]);
  const w=d.createTreeWalker(d,N.SHOW_ELEMENT);eq(w.nextNode(),d.documentElement);
  const seeded=d.querySelector('title');const tx=d.createTreeWalker(seeded,N.SHOW_TEXT);eq(tx.nextNode().data,'before');eq(tx.nextNode(),null);""",
}
with tempfile.TemporaryDirectory() as folder:
    doc=Path(folder)/'trial.html';start=time.monotonic()
    failures=[]
    for name,source in CASES.items():
        doc.write_text('<!doctype html><html><head><title>before</title></head><body><script>'+SETUP+source+';document.title="OK"</script></body></html>')
        p=subprocess.run(['./build/lilt','--enable-local-scripts','--dump',str(doc)],text=True,capture_output=True,timeout=4)
        if p.returncode or 'title="OK"' not in p.stdout or 'scripts=1 errors=0 ' not in p.stdout:
            failures.append((name,p.returncode,p.stdout[:130],p.stderr[:100]))
    if failures:
        print('FAILED',len(failures),[r[0] for r in failures])
        raise RuntimeError(failures[0])
    print('PASS',len(CASES),'local DOM traversal checks, %.3fs'%(time.monotonic()-start))
