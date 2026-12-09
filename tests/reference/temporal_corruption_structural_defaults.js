// Independent structural default identity reference. Run with Node.js 18+.
// Uses integer Number coordinates and BigInt for unsigned64 entropy.
// No C++ execution or hashes of C++ output are involved.

function sha256(bytes) {
 const K=[0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2];
 const a=Array.from(bytes),bits=BigInt(a.length)*8n; a.push(128); while(a.length%64!==56)a.push(0); for(let n=7;n>=0;--n)a.push(Number(bits>>BigInt(n*8)&255n));
 const h=[0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19];
 const rr=(x,n)=>(x>>>n)|(x<<(32-n));
 for(let p=0;p<a.length;p+=64){
  const w=new Uint32Array(64);for(let j=0;j<16;j++)w[j]=(a[p+j*4]<<24)|(a[p+j*4+1]<<16)|(a[p+j*4+2]<<8)|a[p+j*4+3];
  for(let j=16;j<64;j++){const u=w[j-15],v=w[j-2];w[j]=(w[j-16]+(rr(u,7)^rr(u,18)^(u>>>3))+w[j-7]+(rr(v,17)^rr(v,19)^(v>>>10)))>>>0;}
  let [x0,x1,x2,x3,x4,x5,x6,x7]=h;
  for(let j=0;j<64;j++){const t1=(x7+(rr(x4,6)^rr(x4,11)^rr(x4,25))+((x4&x5)^((~x4)&x6))+K[j]+w[j])>>>0;const t2=((rr(x0,2)^rr(x0,13)^rr(x0,22))+((x0&x1)^(x0&x2)^(x1&x2)))>>>0;x7=x6;x6=x5;x5=x4;x4=(x3+t1)>>>0;x3=x2;x2=x1;x1=x0;x0=(t1+t2)>>>0;}
  [x0,x1,x2,x3,x4,x5,x6,x7].forEach((v,j)=>h[j]=(h[j]+v)>>>0);
 }
 return h.map(x=>x.toString(16).padStart(8,"0")).join("");
}
function ascii(s){return Array.from(s,c=>c.charCodeAt(0));}
function sourceIdentity(image){const dim=[];for(const n of[image.w,image.h])for(let j=0;j<4;j++)dim.push((n>>>(j*8))&255);return sha256([...ascii("FAULTMINE-SOURCE-RGBA8-v1"),...dim,...image.p]);}
const mask=(1n<<64n)-1n;
function mix64(v){v=(v^(v>>30n))*0xbf58476d1ce4e5b9n&mask;v=(v^(v>>27n))*0x94d049bb133111ebn&mask;return(v^(v>>31n))&mask;}
function tagHash(tag){let h=14695981039346656037n;for(const c of ascii(tag))h=(h^BigInt(c))*1099511628211n&mask;return h;}
function entropy(tag,words){let v=mix64(0x0123456789abcdefn^0x4641554c544d494en);v=mix64(v^0x12345678n);v=mix64(v^0x9abcdef0n);v=mix64(v^tagHash(tag));for(const word of words)v=mix64(v^BigInt(word));return v;}
function fixture(w,h){const p=[];for(let n=0;n<w*h;n++)p.push((n*47+5)%256,(n*31+91)%256,(n*83+173)%256,[0,1,127,255][n%4]);return{w,h,p};}
const wr=(q,n)=>(q%n+n)%n;
function fracture(input){const{w,h,p}=input,out=[...p];for(let y=0;y<h;y++)for(let x=0;x<w;x++){let sx=x,sy=y;for(let level=3;level>=0;--level){sx=wr(sx,w);sy=wr(sy,h);const side=2**(3+level),half=side/2,page=[Math.floor(sx/side),Math.floor(sy/side),side];if(Number(entropy("temporal-corruption-address-page-v1",page)&255n)>=160)continue;if(level%2===0)sx=Math.floor(sx/side)*side+sx%half;else sy=Math.floor(sy/side)*side+sy%half;}sx=wr(sx,w);sy=wr(sy,h);for(let c=0;c<4;c++)out[(y*w+x)*4+c]=p[(sy*w+sx)*4+c];}return{w,h,p:out};}
function coupling(input){const{w,h,p}=input,out=[...p];for(let y=0;y<h;y++)for(let x=0;x<w;x++)for(let c=0;c<3;c++){let value=p[(y*w+x)*4+c];for(let bit=5;bit<=7;bit++){const d=2**bit;const donorChannel=(c+1)%3;const a=p[(wr(y-d,h)*w+wr(x+d,w))*4+donorChannel]>>bit&1;const b=p[(wr(y+d,h)*w+wr(x-d,w))*4+donorChannel]>>bit&1;const own=p[(y*w+x)*4+c]>>bit&1;const result=own+a+b>=2?1:0;value=(value&~d)|(result<<bit);}out[(y*w+x)*4+c]=value;}return{w,h,p:out};}
function erasure(input){const{w,h,p}=input,out=[...p],tw=16,th=8,nx=Math.ceil(w/tw),ny=Math.ceil(h/th);const lost=(x,y)=>Number(entropy("temporal-corruption-erasure-packet-v1",[x,y,tw,th])&255n)<144;const rays=[[-1,0],[1,0],[0,-1],[0,1]];for(let y=0;y<h;y++)for(let x=0;x<w;x++){const gx=Math.floor(x/tw),gy=Math.floor(y/th);if(!lost(gx,gy))continue;const donors=rays.map(([dx,dy])=>{for(let d=1;d<=8;d++){const bx=wr(gx+dx*d,nx),by=wr(gy+dy*d,ny);if(!lost(bx,by))return{x:wr(bx*tw+x%tw,w),y:wr(by*th+y%th,h),d};}return null;});for(let c=0;c<3;c++){const values=donors.map(d=>d?p[(d.y*w+d.x)*4+c]:0);const axis=(a,b)=>{if(!donors[a]&&!donors[b])return null;if(!donors[a])return values[b];if(!donors[b])return values[a];const da=donors[a].d,db=donors[b].d;return Math.floor((values[a]*db+values[b]*da+Math.floor((da+db)/2))/(da+db));};const H=axis(0,1),V=axis(2,3);const recovered=H!==null&&V!==null?Math.floor((H+V+1)/2):(H??V??0);out[(y*w+x)*4+c]=(p[(y*w+x)*4+c]&15)|(recovered&240);}}return{w,h,p:out};}

const result = (() => {
 if (sha256([]) !== "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" ||
     sha256(ascii("abc")) !== "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
   throw new Error("SHA-256 self-test failed");
 const source=fixture(17,13);
 return {source:sourceIdentity(source),
  "fault.address-fracture":sourceIdentity(fracture(source)),
  "fault.bitplane-coupling":sourceIdentity(coupling(source)),
  "fault.erasure-reconstruction":sourceIdentity(erasure(source))};
})();
console.log(JSON.stringify(result, null, 2));
