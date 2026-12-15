#!/usr/bin/python3
"""Generate only our own static, ephemeral documents, no input option.
The watch identity in the page envelope is a test constant. All URLs
and library/consumer scripts below are synthetic, not site content.
"""
from dataclasses import dataclass
import sys,hashlib
import bound as b
import assembly as a
from bundle import record,final
from box import require

# No guest assumes a spelling, name hash, index or object of interest.
WRITE='window.LiltLibrary=function Book(){};'
READER='''(()=>{
  const k=["Lilt","Library"].join(""), r=window[k];
  if(r.prototype){
    document.getElementById("stage").textContent="Book";
    document.title="Reader ready";
  }
})();'''
READ='/fixture/read.js'
LIB='/fixture/library.js'
def inline(src):return (b.p.tag(src),None)
def asset(path,src,extra=''):
    return b.p.ext(path,src,extra),record(a.ORIGIN+path.encode(),src.encode())
def inert(tag):return tag,None
def blocked(path,extra=''):return inert(b.p.ext(path,'',extra))
def mark(turn,source=1,slot=0,phase=1):return turn|(slot or turn)<<8|phase<<16|source<<24
def late(turn,source=1,slot=0):return mark(turn,source,slot,2)
@dataclass(frozen=True)
class Fixture:
    name:str
    doc:bytes
    entries:tuple
    expected:tuple
    issue:int
    withheld:int
    omission:str
    category:str
    def digest(self):return hashlib.sha256(final(self.doc,self.entries)).digest()

def fixtures():
    rows=[]
    r=asset(READ,READER)
    w=asset(LIB,WRITE)
    def add(name,*programs,at=1,consumer=None,prior=0,removed=0,after=0,lex=0,
            withheld=0,omission='none',category='ordinary'):
        # A one-script CLI exception aborts the transaction. Exercise the
        # normal independent-script path here with a trailing inert no-op
        # when just the throwing consumer would otherwise run.
        if len(programs)-withheld-sum(b.TAG in tag for tag,_ in programs)==1:
            programs=(*programs,inline('void 0;'))
        doc=b.page(''.join(x for x,y in programs))
        source=tuple(y for x,y in programs if y)
        if consumer is None:consumer=mark(at,2) if at else 0
        rows.append(Fixture(name,doc,source,(consumer,prior,removed,after,lex,0,0),
                            at,withheld,omission,category))
    add('absent',r)
    add('earlier sync',w,r,at=0)
    add('earlier inline',inline(WRITE),r,at=0)
    add('later inline',r,inline(WRITE),after=mark(2))
    add('later external',r,w,after=mark(2,2))
    add('later declaration',r,inline('function LiltLibrary(){}'),after=mark(2))
    add('later global var',r,inline('var LiltLibrary=function(){};'),after=mark(2))
    add('later property',r,inline('Object.defineProperty(window,"LiltLibrary",{value:Array});'),after=mark(2))
    add('later computed',r,inline('const n=["Li","lt","Lib","rary"];window[n.join("")]=Array;'),after=mark(2))
    add('earlier lexical only',inline('const LiltLibrary=Array;'),r,at=2,lex=mark(1))
    add('later lexical only',r,inline('let LiltLibrary=Array;'),lex=mark(2))
    add('lexical not an export',inline('class LiltLibrary{}'),r,w,at=2,lex=mark(1),after=mark(3,2))
    add('nested declaration',inline('(()=>{function LiltLibrary(){}})();'),r,at=2)
    add('unreachable declaration',inline('if(false){window.LiltLibrary=Array}'),r,at=2)
    add('decoy before/after',inline('window.Library=Array;'),r,
        inline('window.liltLibrary=Array;window.Alias={LiltLibrary:Array};'),at=2)
    add('prior and deleted',w,inline('delete window.LiltLibrary;'),r,
        at=3,prior=mark(1,2),removed=mark(2))
    add('prior and replaced',inline(WRITE),inline('delete window.LiltLibrary;'),r,
        w,at=3,prior=mark(1),removed=mark(2),after=mark(4,2))
    add('same turn transient',inline(WRITE+'delete window.LiltLibrary;'),r,at=2,
        category='two boundaries cannot prove same-turn writes')
    add('defer before reader',asset(LIB,WRITE,' defer'),r,consumer=mark(1,2,2),after=mark(2,4,1))
    add('async before reader',asset(LIB,WRITE,' async'),r,consumer=mark(1,2,2),after=mark(2,3,1),
        category='fixed-order queue, not a network race')
    add('both defer in source order',asset(LIB,WRITE,' defer'),asset(READ,READER,' defer'),at=0)
    add('defer after deferred reader',asset(READ,READER,' defer'),asset(LIB,WRITE,' defer'),
        consumer=mark(1,4),after=mark(2,4))
    add('async before deferred library',asset(LIB,WRITE,' defer'),asset(READ,READER,' async'),
        consumer=mark(1,3,2),after=mark(2,4,1),category='fixed-order queue, not a network race')
    add('promise before reader',inline('Promise.resolve().then(()=>{'+WRITE+'});'),r,at=0)
    add('promise after fault',asset(READ,'Promise.resolve().then(()=>{'+WRITE+'});'+READER),
        inline('void 0;'),after=late(1,2))
    add('event after fault',inline('document.addEventListener("DOMContentLoaded",()=>{'+WRITE+'});'),
        r,at=2,after=late(2,2))
    add('inert data does not execute',inert(b.p.tag('{"spelling":"LiltLibrary"}',b.TAG)),r,
        consumer=mark(1,2,2))
    add('earlier accessor not a miss',inline('Object.defineProperty(window,"LiltLibrary",{get(){return undefined}});'),
        r,at=2,consumer=0)
    add('earlier present undefined',inline('window.LiltLibrary=void 0;'),r,at=2,consumer=0)
    add('same key on another object',asset(READ,READER.replace('r=window[k]','r=({})[k]')),w,consumer=0)
    add('named read not indexed',asset(READ,READER.replace('r=window[k]','r=window.LiltLibrary')),w,consumer=0)
    add('absent keyed through local',
        asset(READ,READER.replace('r=window[k]','r=window[k], other=window[k+"Other"]')),
        inline('window.LiltLibraryOther=Array;'),w,after=mark(3,2))
    add('earlier caught tagged failure',asset(READ,'try{const k="LiltExtra";window[k].prototype;}catch{}'+READER),
        inline('window.LiltExtra=Array;'),w,after=mark(3,2))
    # A shape matching the *kind of issue*, not the site's script source.
    six=[inline('window.phase='+str(i)+';') for i in range(6)]
    add('seventh and deferred',asset(LIB,WRITE,' defer'),*six,r,at=7,consumer=mark(7,2,8),after=mark(8,4,1))
    add('seventh no provider',*six,r,at=7)
    # Refusals have NO source record. No attempt is made to infer which
    # bytes a real declined external would have contributed.
    for label,path,reason in (
        ('query',LIB+'?rev=4','query'),('fragment',LIB+'#revision','fragment'),
        ('relative','./library.js','not an absolute local path'),
        ('extension','/fixture/provider.mjs','not .js'),
        ('extensionless','/fixture/provider','not .js'),
        ('path segments','/fixture/./provider.js','path segment'),
        ('foreign origin','https://elsewhere.invalid/lib.js','not an absolute local path')):
        add(label+' withheld',blocked(path),r,withheld=1,omission=reason,category='diagnostic profile grammar')
    add('missing nonce',inert(b.p.tag('','src="'+LIB+'"')),r,withheld=1,
        omission='nonce not authorized',category='document policy and profile')
    add('module outside profile',blocked(LIB,' type="module"'),r,withheld=1,omission='not a classic script',
        category='diagnostic classic-only acquisition')
    add('inline withheld',inert(b.p.tag(WRITE,'nonce="Wrong"')),r,withheld=1,
        category='inline authorization withheld; no inferred declaration')
    add('earlier omission and later real provider',blocked('/fixture/skip.js?v=2'),r,w,
        after=mark(2,2),withheld=1,omission='query',category='diagnostic profile grammar')
    require(len({x.digest() for x in rows})==len(rows),'duplicate synthetic transcript')
    return rows
if __name__=='__main__':
    require(sys.argv[1:]==['--pins'],'pin generation only')
    print('/* AUTOGENERATED: immutable synthetic transcripts only. */')
    print('static const guint8 boot_pins[][32]={')
    for row in fixtures():print('    {'+','.join('0x%02x'%v for v in row.digest())+'},')
    print('};')
