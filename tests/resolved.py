#!/usr/bin/python3
"""Project CSSOM and resolved presentation checks, no remote navigation."""
import subprocess,tempfile
from pathlib import Path

PREFIX="""<!doctype html><html><head><meta charset="utf-8"><style>
body{margin:0;color:#445566;font-size:17px}
article{color:blue;opacity:.7}
#box{display:block;box-sizing:border-box;width:226px;height:126px;padding:8px 10px;margin:4px 5px 6px;
border:3px solid #01627a;background-color:rgba(0,255,100,.5);position:relative;top:3px;left:2px;
overflow:hidden;border-radius:7px;font-weight:bold;text-transform:uppercase}
#box .child{font-style:italic;line-height:28px;letter-spacing:1px;margin-left:11px}
#masked{display:none;width:147px}
#chain{display:flex;visibility:hidden}
@media (max-width:700px){#box{background-color:lime; width:204px;opacity:.25}}
</style></head><body><article id=box><div class=child id=part></div></article>
<div id=masked></div><div id=chain></div><span id=inline style="color:red; width:10px; color:green!important"></span>
<script>
const stage=document.querySelector('#box'), unit=document.querySelector('#part'), leaf=document.querySelector('#inline');
const css=getComputedStyle(stage), child=getComputedStyle(unit), muted=document.querySelector('#masked');
const eq=(a,b)=>{if(!Object.is(a,b))throw Error(String(a)+' != '+String(b))};
const fail=(fn,name)=>{try{fn()}catch(e){eq(e.name,name);return}throw Error('no failure')};
try{
"""
CASES={
'types':"""
 eq(css instanceof CSSStyleDeclaration,true);eq(css instanceof CSSStyleProperties,true);
 eq(leaf.style instanceof CSSStyleDeclaration,true);eq(css===getComputedStyle(stage),false);
 eq(leaf.style===leaf.style,true);eq(Object.prototype.toString.call(css),'[object CSSStyleProperties]');
 eq(Object.getPrototypeOf(CSSStyleProperties),CSSStyleDeclaration);
 fail(()=>new CSSStyleDeclaration(),'TypeError');fail(()=>new CSSStyleProperties(),'TypeError');
""",
'paint':"""
 eq(css.color,'rgb(0, 0, 255)');eq(css.getPropertyValue('COLOR'),css.color);
 eq(css.backgroundColor,'rgba(0, 255, 100, 0.5)');eq(css['background-color'],css.backgroundColor);
 eq(css.opacity,'0.7');eq(css.getPropertyPriority('color'),'');eq(css.cssText,'');
""",
'box':"""
 eq(css.display,'block');eq(css.width,'226px');eq(css.height,'126px');eq(css.boxSizing,'border-box');
 eq(css.width,stage.getBoundingClientRect().width+'px');
 eq(css.boxSizing,css.getPropertyValue('box-sizing'));eq(css.top,'3px');eq(css.left,'2px');
 eq(css.position,'relative');eq(css.overflow,'hidden');eq(css.overflowY,'hidden');
""",
'edges':"""
 eq(css.padding,'8px 10px');eq(css.paddingTop,'8px');eq(css.paddingRight,'10px');
 eq(css.margin,'4px 5px 6px');eq(css.marginLeft,'5px');eq(css.marginBottom,'6px');
 eq(css.borderWidth,'3px');eq(css.borderBottomWidth,'3px');eq(css.borderTopLeftRadius,'7px');
""",
'cascade':"""
 eq(child.color,css.color);eq(child.fontSize,'17px');eq(child.fontWeight,'700');
 eq(child.fontStyle,'italic');eq(child.lineHeight,'28px');eq(child.letterSpacing,'1px');
 eq(child.textTransform,'uppercase');eq(child.marginLeft,'11px');eq(child.opacity,'1');
 eq(getComputedStyle(leaf).color,'rgb(0, 128, 0)');
""",
'no box':"""
 eq(getComputedStyle(muted).display,'none');eq(getComputedStyle(muted).width,'147px');
 eq(muted.getClientRects().length,0);eq(getComputedStyle(document.getElementById('chain')).display,'flex');
 eq(getComputedStyle(document.getElementById('chain')).visibility,'hidden');
 const detached=document.createElement('div'), empty=getComputedStyle(detached);
 eq(empty.display,'');eq(empty.length,0);eq(empty.item(0),'');
""",
'index':"""
 eq(css.item(0),css[0]);eq(css.item(-1),'');eq(css[css.length],undefined);
 eq(css.item(css.length),'');eq(css.getPropertyValue('not-a-style'),'');
 eq(css.length>=35,true);
 for(let i=0;i<css.length;i++){eq(css[i],css.item(i));eq(css.getPropertyValue(css[i]).length>0,true)}
""",
'immutable':"""
 for (const change of [()=>css.width='22px',()=>css['background-color']='red',()=>css.cssText='display:none',
                      ()=>css.removeProperty('color'),()=>css.setProperty('color','red')])
   fail(change,'NoModificationAllowedError');
 eq(css.width,'226px');eq(stage.getAttribute('style'),null);
""",
'invalid receiver':"""
 for(const x of [null,document,document.createTextNode('x'),{},css])fail(()=>getComputedStyle(x),'TypeError');
 fail(()=>getComputedStyle(stage,'::slotted(div)'),'TypeError');fail(()=>getComputedStyle(stage,'::part(head)'),'TypeError');
 fail(()=>css.getPropertyValue.call({},'width'),'TypeError');
 eq(getComputedStyle(stage,null).width,'226px');
""",
'inline':"""
 const decl=leaf.style;eq(decl.length,2);eq(decl.item(0),'color');eq(decl.item(1),'width');eq(decl.item(2),'');
 eq(decl.getPropertyPriority('color'),'important');eq(decl.color,'green');
 decl.backgroundColor='red';eq(decl.length,3);eq(decl['background-color'],'red');
 eq(decl.removeProperty('background-color'),'red');eq(decl.length,2);decl.width=null;eq(decl.length,1);
""",
'declaration-list':"""
 const d=leaf.style;
 eq([...d].join(' '),'color width');eq(d[0],'color');eq(d.item(1),d[1]);
 leaf.setAttribute('style','padding: 10px 17px; color:green');
 eq(d.length,5);eq(d[4],'color');eq(d.paddingLeft,'17px');eq(d.padding,'10px 17px');
 eq(d.removeProperty('padding'),'10px 17px');eq(d[0],'color');eq(1 in d,false);
 leaf.removeAttribute('style');eq(0 in d,false);eq([...d].length,0);
""",
'declaration-write':"""
 const d=leaf.style;
 leaf.style='padding: 3px 4px !important; padding-left: 9px; left: 1px';
 eq(leaf.style,d);eq(d.getPropertyPriority('padding-left'),'important');eq(d.paddingLeft,'4px');
 eq(d.cssText,'padding: 3px 4px !important; left: 1px;');
 d.paddingRight='6px';eq(d.getPropertyPriority('padding'),'');eq(d.padding,'');eq(d.paddingRight,'6px');
 d.cssText='';eq(d.length,0);eq(leaf.hasAttribute('style'),true);
""",
'declaration-noop':"""
 const d=unit.style;eq(unit.hasAttribute('style'),false);
 d.removeProperty('width');d.setProperty('not-real','10px');d.width=-2;d.height='10';d.color=undefined;
 eq(unit.hasAttribute('style'),false);d.color='black';d.setProperty('color','gold','bogus');eq(d.color,'black');
 d.setProperty('color','red',undefined);eq(d.color,'red');d.setProperty('color',null);eq(d.color,'');
""",
'declaration-color':"""
 const d=leaf.style;
 d.color='hsl(120, 100%, 50%)';eq(d.color,'rgb(0, 255, 0)');
 d.color='rgb(0, 50%, 50%)';eq(d.color,'rgb(0, 255, 0)');
 d.backgroundColor='#aabbcc80';eq(d.backgroundColor,'rgba(170, 187, 204, 0.5)');
 d.color='rgba(100%,0%,100%,.25)';eq(d.color,'rgba(255, 0, 255, 0.25)');
""",
'viewport':"""
 eq(innerWidth,640);eq(css.width,'204px');eq(css.opacity,'0.25');eq(css.backgroundColor,'rgb(0, 255, 0)');
"""
}
TAIL=""";document.title='pass'}catch(e){document.title='failed '+e.name+' '+e.message}</script></body></html>"""
def main():
    with tempfile.TemporaryDirectory(dir='tmp') as tmp:
        file=Path(tmp)/'style.html'
        fails=[]
        for engine in ('quickjs','v8'):
            passed=0
            for label,test in CASES.items():
                file.write_text(PREFIX+test+TAIL)
                cmd=['./build/lilt','--dump','--enable-local-scripts','--js-engine',engine,
                     '--width','640' if label=='viewport' else '800','--height','600',str(file)]
                p=subprocess.run(cmd,text=True,capture_output=True,timeout=7)
                if p.returncode or 'title="pass"' not in p.stdout or 'scripts=1 errors=0' not in p.stdout:
                    fails.append((engine,label,p.returncode,p.stdout[:145],p.stderr[:90]))
                else:passed+=1
            print(f'{engine} computed style: {passed}/{len(CASES)} CSSOM, box and paint groups')
        if fails:
            for x in fails:print(x)
            raise SystemExit(1)
if __name__=='__main__':main()
