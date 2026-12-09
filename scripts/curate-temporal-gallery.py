#!/usr/bin/env python3
"""Build the offline selected-work desk from exact exported CPU frames.

This is a disposable presentation, never a score or provenance authority. The
selection file records human-readable artistic decisions; metrics remain named
measurements and never become a scalar aesthetic fitness score.
"""
import argparse
import hashlib
import html
import importlib.util
import json
from pathlib import Path
import re

from PIL import Image

spec = importlib.util.spec_from_file_location(
    "faultmine_review", Path(__file__).with_name("verify-research-review.py"))
review = importlib.util.module_from_spec(spec)
spec.loader.exec_module(review)


PAGE = r'''<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>FAULTMINE — artificial memory / selected works</title>
<style>
:root{color-scheme:dark;--paper:#efe9da;--muted:#b5b7ad;--ink:#101516;--line:#3f4b49;--accent:#c7e1b7}
*{box-sizing:border-box}body{margin:0;background:var(--ink);color:var(--paper);font:16px/1.55 system-ui,sans-serif}
header,main,footer{max-width:1440px;margin:auto;padding:38px 5vw}header{padding-top:60px;border-bottom:1px solid var(--line)}
.eyebrow{font:12px/1.5 ui-monospace,monospace;letter-spacing:.16em;text-transform:uppercase;color:var(--accent)}
h1{font-size:clamp(38px,5vw,74px);font-weight:500;line-height:1.03;letter-spacing:-.055em;margin:22px 0}h2{font-size:27px;font-weight:500;letter-spacing:-.025em}
p{max-width:82ch}a{color:var(--accent)}small,.muted{color:var(--muted)}button,select,input{font:inherit}button,select{border:1px solid #67716a;background:#1b2423;color:var(--paper);padding:8px 12px;border-radius:2px}button{cursor:pointer}button:hover{border-color:var(--accent)}button:focus-visible,a:focus-visible,select:focus-visible,input:focus-visible{outline:2px solid var(--accent);outline-offset:3px}
.viewer{display:grid;grid-template-columns:minmax(0,2fr) minmax(260px,1fr);gap:28px}.canvas{background:#070a0a;border:1px solid var(--line);min-height:180px}.canvas img{display:block;width:100%;height:auto;object-fit:contain;image-rendering:auto}.compare{display:grid;grid-template-columns:1fr 1fr;gap:10px}.compare[hidden]{display:none}.compare figure{margin:0}.compare figcaption{font-size:12px;color:var(--muted);overflow-wrap:anywhere}.controls{display:flex;flex-wrap:wrap;gap:8px;margin:16px 0;align-items:center}#seek{width:100%;accent-color:var(--accent)}#status{font:13px/1.6 ui-monospace,monospace;min-height:42px}.links{font-size:14px;line-height:2}#description{font-size:17px}.facts{font-size:13px;color:var(--muted);overflow-wrap:anywhere}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(245px,1fr));gap:24px}.card{border-top:1px solid var(--line);padding-top:16px}.card img{width:100%;height:auto;background:#070a0a}.card button{width:100%;text-align:left;border:0;background:transparent;padding:0}.card h3{margin:12px 0 5px;font-size:20px;font-weight:500}.card p{font-size:14px;color:var(--muted);margin-top:7px}.tag{font:11px ui-monospace,monospace;letter-spacing:.12em;text-transform:uppercase;color:var(--accent)}.table-wrap{overflow:auto}table{width:100%;border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:10px;border-bottom:1px solid var(--line);vertical-align:top}th{color:var(--muted);font-weight:400}td:last-child{max-width:75ch}.rule{border-top:1px solid var(--line);margin-top:44px;padding-top:18px}footer{font-size:13px;color:var(--muted);border-top:1px solid var(--line)}code{font-size:12px}details{margin:14px 0}summary{cursor:pointer;color:var(--accent)}@media(max-width:780px){.viewer{grid-template-columns:1fr}header,main,footer{padding:24px 6vw}.compare{grid-template-columns:1fr}}
</style>
<header><div class="eyebrow">FAULTMINE / Temporal corruption renaissance 002 / Draft · HOLD</div>
<h1>Artificial memory.<br>Local failures. Unstable repair.</h1>
<p>Selected evolving works made with explicit digital faults. Order is disturbed, remembered, transported and reconstructed. Every frame is CPU authored; each work retains its score, sources and ordered ancestry.</p>
<p class="muted">This desk plays exported frames at a presentation rate you choose. Author clocks, masks, keys and recovery in the native application. Physical owner review and production admission remain open.</p></header>
<main><section class="viewer" aria-label="Exact exported frame player"><div>
<div class="canvas"><img id="frame" alt="Selected canonical CPU frame"></div>
<div class="controls"><button id="play">Play</button><button id="back">Previous tick</button><button id="next">Next tick</button><button id="pin">Pin A</button><button id="clear">Clear A</button><label>Presentation fps <select id="fps"><option>5</option><option selected>10</option><option>15</option><option>24</option><option>30</option></select></label></div>
<label for="seek">Exact exported tick</label><input id="seek" type="range" min="0" value="0"><div id="status" aria-live="polite"></div>
<div id="comparison" class="compare" hidden><figure><div class="canvas"><img id="a" alt="Pinned comparison A"></div><figcaption id="a-caption"></figcaption></figure><figure><div class="canvas"><img id="b" alt="Current comparison B"></div><figcaption id="b-caption"></figcaption></figure></div>
</div><aside><div id="decision" class="tag"></div><h2 id="title"></h2><p id="description"></p><div id="links" class="links"></div><p id="facts" class="facts"></p><details><summary>Thirteen temporal measurements</summary><div id="metrics" class="table-wrap"></div></details><p class="muted">A metric describes a measured property at the recorded thresholds and lag. It does not measure artistic merit or prove a causal mechanism.</p></aside></section>
<section class="rule"><h2>Selected works</h2><p>Read the selection reasons, then inspect a sequence. Holds and exact returns are intentional temporal outcomes; distinct-pixel counts are evidence, not rankings.</p><div id="selected" class="grid"></div></section>
<section class="rule"><h2>Compare the full experiment</h2><div class="controls"><label>Order by named measurement <select id="order"><option value="catalogue">Catalogue order</option></select></label></div><p class="muted">Values are full-sequence means on a 0–65535 scale. Unavailable history remains unavailable. Sorting is a discovery aid, not an automatic selection.</p><div class="table-wrap"><table><thead><tr><th>Study</th><th>Decision</th><th id="metric-heading">Frames / distinct pixels</th><th>Selection reason</th></tr></thead><tbody id="experiments"></tbody></table></div></section>
<section class="rule"><h2>Continue a work in FAULTMINE</h2><p>Open the native Score controls and choose the linked <code>piece.fmscore</code>. Pause, step, seek, run analysis, inspect the contact strip and pin an A/B comparison. Choose <strong>Edit draft</strong>, edit an existing key through the ordinary typed controls, and use <strong>Replace key</strong>. Choose <strong>Score → Preview draft</strong> to reconstruct the full history before analysis. Close playback to return to editing, save under a new name in a personal folder outside the evaluator, reopen and export. The saved bundle retains the original score and its proof as ordered manual ancestry.</p><p>Keep source banks and sidecars with each score. A <code>stack.fmproj</code> opens its initial editable stack; the complete score defines temporal replay. Read <a href="docs/OWNER_TEMPORAL_STUDIO.md">the complete native walkthrough</a>. Run <code>VERIFY-TEMPORAL.cmd</code> before personal edits. The package inventory and fresh CPU replay route are read-only.</p></section>
</main><footer>Original procedural sources: FAULTMINE temporal source contract 1. Photographic studies, where present: NASA Apollo 11 image AS11-44-6550, credited to NASA, normalized once into an included canonical BMP. Altered outputs are FAULTMINE artworks, not NASA scientific imagery or an endorsement. Source receipts and the complete selection trail accompany the package.</footer>
<script>
'use strict';const works=__WORKS__,metricNames=__METRICS__;let chosen=0,tick=0,timer=null,pinned=null,requested=0;
const $=id=>document.getElementById(id),escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
function stop(){if(timer!==null)clearTimeout(timer);timer=null;$('play').textContent='Play'}
function path(w,n){return w.path+'/frames/frame-'+String(n).padStart(6,'0')+'.bmp'}
function show(n){const w=works[chosen];tick=Math.max(0,Math.min(w.frames-1,n));$('seek').value=tick;const token=++requested,frameTick=tick;const candidate=new Image();$('status').textContent='Loading exact exported tick '+tick+'…';candidate.onload=()=>{if(token!==requested)return;$('frame').src=candidate.src;$('status').textContent='Tick '+frameTick+' / '+(w.frames-1)+' · '+w.width+' × '+w.height+' · exported CPU pixels';if(pinned){$('b').src=candidate.src;$('b-caption').textContent=w.title+' · tick '+frameTick}if(timer!==null)timer=setTimeout(()=>show((frameTick+1)%w.frames),1000/Number($('fps').value))};candidate.onerror=()=>{if(token!==requested)return;stop();$('status').textContent='Frame could not be loaded. Keep the complete extracted package together.'};candidate.src=path(w,tick)}
function select(i){stop();chosen=i;const w=works[i];$('title').textContent=w.title;$('decision').textContent=w.decision;$('description').textContent=w.reason;$('seek').max=w.frames-1;$('facts').textContent=w.frames+' ticks · '+w.distinct_pixels+' distinct pixel identities · '+w.review_scope+' · Score '+w.score_identity;
const links=[['piece.fmscore','Score file'],['stack.fmproj','Editable initial stack'],['OPEN-SCORE.html','Complete score review'],['contact-sheet.bmp','Twelve exact ticks'],['temporal-analysis.json','Full measurements']].map(([p,n])=>[w.path+'/'+p,n]);if(w.motion_preview)links.push([w.motion_preview,'Lossless motion preview']);$('links').innerHTML=links.map(([p,n])=>'<a href="'+escape(p)+'">'+n+'</a>').join(' · ');
$('metrics').innerHTML='<table><tr><th>Measurement</th><th>Mean / available samples</th></tr>'+metricNames.map(k=>{const m=w.summary[k];return '<tr><td>'+escape(k)+'</td><td>'+(m.mean===null?'Unavailable':m.mean+' / '+m.samples)+'</td></tr>'}).join('')+'</table>';show(w.hero_tick)}
$('play').onclick=()=>{if(timer!==null){stop();return}timer=0;$('play').textContent='Pause';show(tick)};$('back').onclick=()=>{stop();show(tick-1)};$('next').onclick=()=>{stop();show(tick+1)};$('seek').oninput=()=>{stop();show(Number($('seek').value))};$('fps').onchange=()=>{if(timer!==null){stop();timer=0;$('play').textContent='Pause';show(tick)}};
$('pin').onclick=()=>{pinned={work:chosen,tick};$('a').src=path(works[chosen],tick);$('a-caption').textContent=works[chosen].title+' · tick '+tick;$('comparison').hidden=false;$('b').src=path(works[chosen],tick);$('b-caption').textContent=$('a-caption').textContent};$('clear').onclick=()=>{pinned=null;$('comparison').hidden=true};
works.forEach((w,i)=>{if(w.decision!=='selected')return;const card=document.createElement('article');card.className='card';card.innerHTML='<button><img loading="lazy" src="'+escape(w.thumbnail)+'" alt="'+escape(w.title)+'"><h3>'+escape(w.title)+'</h3></button><div class="tag">'+w.frames+' ticks / '+w.distinct_pixels+' pixel identities</div><p>'+escape(w.reason)+'</p>';card.querySelector('button').onclick=()=>{select(i);window.scrollTo({top:document.querySelector('.viewer').offsetTop-20,behavior:'smooth'})};$('selected').append(card)});
metricNames.forEach(k=>{const o=document.createElement('option');o.value=k;o.textContent=k;$('order').append(o)});
function table(){const key=$('order').value,ids=works.map((_,i)=>i);if(key!=='catalogue')ids.sort((a,b)=>{const av=works[a].summary[key].mean,bv=works[b].summary[key].mean;return av===null?(bv===null?a-b:1):bv===null?-1:bv-av||a-b});$('metric-heading').textContent=key==='catalogue'?'Frames / distinct pixels':key+' mean';$('experiments').replaceChildren();ids.forEach(i=>{const w=works[i],row=document.createElement('tr');row.innerHTML='<td><button>'+escape(w.title)+'</button></td><td>'+escape(w.decision)+'</td><td>'+(key==='catalogue'?w.frames+' / '+w.distinct_pixels:(w.summary[key].mean??'Unavailable'))+'</td><td>'+escape(w.reason)+'</td>';row.querySelector('button').onclick=()=>{select(i);window.scrollTo({top:document.querySelector('.viewer').offsetTop-20,behavior:'smooth'})};$('experiments').append(row)})} $('order').onchange=table;table();select(Math.max(0,works.findIndex(w=>w.decision==='selected')));
</script></html>
'''


def build(root, selection_path):
    selection = review.parse_json(selection_path.read_bytes())
    if selection["selection_version"] != 1:
        raise ValueError("Unknown selection contract")
    output = root / "selected"
    output.mkdir(exist_ok=True)
    rows = []
    for entry in selection["works"]:
        relative = entry["path"]
        if not re.fullmatch(r"(?:temporal|exhibition|exploration)/[A-Za-z0-9_-]+", relative):
            raise ValueError("Unsafe study path")
        work = root / relative
        manifest = review.parse_json((work / "frames.json").read_bytes())
        analysis = review.parse_json((work / "temporal-analysis.json").read_bytes())
        if manifest["begin"] != 0 or manifest["score_identity"] != analysis["score_identity"]:
            raise ValueError("Selection score identity or frame range differs")
        frame_count = manifest["end"]
        if not 1 <= frame_count <= 4096 or len(manifest["frames"]) != frame_count:
            raise ValueError("Incomplete selected sequence")
        hero = entry["hero_tick"]
        if type(hero) is not int or not 0 <= hero < frame_count:
            raise ValueError("Hero tick is outside the canonical sequence")
        image_path = work / "frames" / f"frame-{hero:06d}.bmp"
        image = review.decode_bmp(image_path.read_bytes())
        receipt = manifest["frames"][hero]["receipt"]
        if receipt["frame_index"] != hero or review.normalized_identity(image) != receipt["output_identity"]:
            raise ValueError("Selected frame disagrees with its canonical receipt")
        pixels = Image.frombytes("RGBA", image[:2], image[2])
        thumb_name = relative.replace("/", "-") + ".png"
        # Presentation-only sample, explicitly separate from the exact player.
        pixels.resize((384, 256), Image.Resampling.NEAREST).save(output / thumb_name)
        for name in ("piece.fmscore", "stack.fmproj", "OPEN-SCORE.html", "contact-sheet.bmp", "temporal-analysis.json"):
            if not (work / name).is_file():
                raise ValueError("Selected-work link is missing: " + relative + "/" + name)
        rows.append({**entry, "frames": frame_count, "width": image[0], "height": image[1],
                     "score_identity": manifest["score_identity"],
                     "distinct_pixels": len({r["receipt"]["output_identity"] for r in manifest["frames"]}),
                     "thumbnail": "selected/" + thumb_name,
                     "hero_pixel_identity": receipt["output_identity"],
                     "summary": analysis["analysis"]["summary"],
                     "motion_preview": ("motion-previews/" + work.name + ".png") if (root / "motion-previews" / (work.name + ".png")).is_file() else None})
    metric_names = list(rows[0]["summary"])
    safe_json = lambda value: json.dumps(value, ensure_ascii=True).replace("<", "\\u003c")
    page = PAGE.replace("__WORKS__", safe_json(rows)).replace("__METRICS__", safe_json(metric_names))
    (root / "SELECTED-WORKS.html").write_text(page, encoding="utf-8")
    report = {"presentation_version": 1, "selection_sha256": hashlib.sha256(selection_path.read_bytes()).hexdigest(),
              "selected_count": sum(w["decision"] == "selected" for w in rows),
              "study_count": len(rows), "works": rows}
    (output / "selection-receipt.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "works"}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--selection", type=Path, required=True)
    args = parser.parse_args()
    build(args.root, args.selection)
