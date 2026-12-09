#!/usr/bin/env python3
"""Adversarial qualification of the temporal study campaign executable."""
import argparse
import hashlib
import json
import pathlib
import shutil
import subprocess
import tempfile
import time

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--temporal",required=True,type=pathlib.Path)
    parser.add_argument("--report",required=True,type=pathlib.Path)
    args=parser.parse_args()
    executable=args.temporal.resolve()
    checks=[]; commands=[]
    def check(name,condition):
        checks.append({"name":name,"passed":bool(condition)})
        if not condition:
            raise AssertionError(name)
    def invoke(directory,*extra,success=True,count=20,frames=12,width=40,height=32,edition=1):
        command=[str(executable),"--out",str(directory),"--count",str(count),"--frames",str(frames),
                 "--width",str(width),"--height",str(height),"--seed","20261208","--edition",str(edition),*extra]
        start=time.perf_counter()
        result=subprocess.run(command,capture_output=True,text=True,encoding="utf-8",timeout=180)
        commands.append({"arguments":command[1:],"returncode":result.returncode,
                         "seconds":time.perf_counter()-start,"stdout":result.stdout,"stderr":result.stderr})
        if (result.returncode==0)!=success:
            raise AssertionError("unexpected command outcome: "+repr(command)+"\n"+result.stdout+result.stderr)
        return result
    def snapshot(directory):
        return {str(p.relative_to(directory)):(hashlib.sha256(p.read_bytes()).hexdigest(),p.stat().st_mtime_ns)
                for p in directory.rglob("*") if p.is_file()}
    try:
        with tempfile.TemporaryDirectory(prefix="faultmine-temporal-") as scratch:
            root=pathlib.Path(scratch); output=root/"campaign"
            invoke(output,"--stop-after","5")
            first=output/"01-vault-ignition"
            check("interruption retains exactly five complete BMPs",len(list((first/"frames").glob("*.bmp")))==5)
            check("interruption has no false complete manifest",not (output/"campaign.json").exists() and not (first/"frames.json").exists())
            check("interruption releases both writer leases",not list(output.rglob(".faultmine-writing")))
            source=next((first/"sources").glob("*.bmp"))
            original=source.read_bytes()
            corrupted=bytearray(original);corrupted[-2]^=64;source.write_bytes(corrupted)
            before=snapshot(output)
            result=invoke(output,"--resume",success=False)
            check("changed immutable source rejected before ancillary work","immutable campaign source identity changed" in result.stderr)
            check("failed changed-source resume leaves every byte and mtime",snapshot(output)==before)
            source.write_bytes(original)
            invoke(output,"--resume")
            campaign=json.loads((output/"campaign.json").read_text())
            check("twenty candidate works complete",campaign["complete"] and len(campaign["works"])==20)
            check("all 240 canonical frames materialized",len(list(output.glob("*/frames/*.bmp")))==240)
            check("all normal editable projects exist",len(list(output.glob("*/stack.fmproj")))==20)
            check("all temporal descriptor records exist",len(list(output.glob("*/temporal-analysis.json")))==20)
            check("eight retained morph/excavation trajectories",len(list(output.glob("*/piece.trajectory.json")))==8)
            check("generated request bound covers all sources",len(json.loads((output/"campaign.plan.json").read_text())["works"])==20)
            before=snapshot(output)
            invoke(output,"--verify")
            check("fresh verification is completely read-only",snapshot(output)==before)
            invoke(output,"--resume")
            check("completed resume preserves all bytes and mtimes",snapshot(output)==before)
            relocated=root/"relocated-\u03b4-\u4f5c\u54c1"
            shutil.copytree(output,relocated)
            before=snapshot(relocated)
            invoke(relocated,"--verify")
            check("Unicode relocation fresh-replays without rewriting",snapshot(relocated)==before)
            for relative in [
                "campaign.plan.json","campaign.json","OPEN-TEMPORAL-STUDIES.html",
                "01-vault-ignition/piece.fmscore","01-vault-ignition/study-source-recipes.json",
                "01-vault-ignition/temporal-analysis.json","01-vault-ignition/key-00.fmgenome",
                "01-vault-ignition/stack.fmproj","01-vault-ignition/contact-sheet.json",
                "01-vault-ignition/frames/frame-000003.receipt.json",
                "13-vault-fracture-morph/piece.trajectory.json"]:
                target=relocated/relative; good=target.read_bytes();target.write_bytes(good+b"\n ")
                before=snapshot(relocated);invoke(relocated,"--verify",success=False)
                check("altered "+relative+" rejected read-only",snapshot(relocated)==before)
                target.write_bytes(good)
            image=relocated/"01-vault-ignition/frames/frame-000004.bmp"
            good=image.read_bytes();bad=bytearray(good);bad[-3]^=32;image.write_bytes(bad)
            before=snapshot(relocated);invoke(relocated,"--verify",success=False)
            check("pixel tampering fails canonical fresh replay",snapshot(relocated)==before)
            image.write_bytes(good)
            source=next((relocated/"01-vault-ignition/sources").glob("*.bmp"))
            good=source.read_bytes();source.unlink();before=snapshot(relocated)
            invoke(relocated,"--verify",success=False)
            check("missing source verification is read-only",snapshot(relocated)==before)
            source.write_bytes(good)
            before=snapshot(relocated)
            invoke(relocated,"--verify",count=19,success=False)
            check("changed immutable request rejected without output changes",snapshot(relocated)==before)
            excessive=root/"excessive"
            invoke(excessive,count=20,frames=192,width=1024,height=1024,success=False)
            check("resource refusal precedes directory creation",not excessive.exists())
            unknown=root/"unknown"
            invoke(unknown,"--quality","half",success=False)
            check("no hidden quality option",not unknown.exists())
            invoke(output,success=False)
            check("create refuses existing data",True)
            broken=root/"malformed"
            invoke(broken,"--frames","0",success=False)
            check("duplicate or zero dimensions/ranges rejected",not broken.exists())
            check("all analysis ranges complete and explicit",
                all(json.loads(p.read_text())["analysis"]["complete"] for p in output.glob("*/temporal-analysis.json")))
            # A count-1 partial campaign already contains every source named by its
            # plan. Benchmark admission must inspect completion and frame records too.
            partial_benchmark=root/"partial-benchmark"
            invoke(partial_benchmark,"--stop-after","5",count=1)
            before=snapshot(partial_benchmark)
            rejected=invoke(partial_benchmark,"--benchmark",count=1,success=False)
            check("benchmark rejects an interrupted one-work campaign without writes",
                  not (partial_benchmark/"campaign.json").exists() and
                  len(list(partial_benchmark.glob("*/frames/*.bmp")))==5 and
                  snapshot(partial_benchmark)==before and not rejected.stdout)
            invoke(partial_benchmark,"--resume",count=1)
            before=snapshot(partial_benchmark)
            complete_benchmark=json.loads(invoke(partial_benchmark,"--benchmark",count=1).stdout)
            check("completed one-work benchmark is admitted without rewriting",
                  len(complete_benchmark["works"])==1 and snapshot(partial_benchmark)==before)
            target=partial_benchmark/"01-vault-ignition/frames/frame-000006.bmp"
            good=target.read_bytes();bad=bytearray(good);bad[-2]^=64;target.write_bytes(bad)
            before=snapshot(partial_benchmark)
            rejected=invoke(partial_benchmark,"--benchmark",count=1,success=False)
            check("benchmark rejects retained pixel tampering without writes",
                  snapshot(partial_benchmark)==before and not rejected.stdout)
            target.write_bytes(good)
            target=partial_benchmark/"campaign.json"
            good=target.read_bytes();target.write_bytes(good+b"\n ")
            before=snapshot(partial_benchmark)
            rejected=invoke(partial_benchmark,"--benchmark",count=1,success=False)
            check("benchmark rejects altered completion records without writes",
                  snapshot(partial_benchmark)==before and not rejected.stdout)
            target.write_bytes(good)
            before=snapshot(output)
            measured=json.loads(invoke(output,"--benchmark").stdout)
            check("CPU benchmark has three explicit trials and exact sequence witnesses",
                measured["trials"]==3 and len(measured["works"])==20 and
                all(len(w["canonical_replay_us"])==3 and len(w["output_and_receipt_sequence_sha256"])==64 for w in measured["works"]))
            check("CPU benchmark is read-only and includes all attempted trials",snapshot(output)==before and
                  measured["total_pixel_operator_visit_bound"]==3*measured["pixel_operator_visit_bound_per_sweep"] and
                  measured["untimed_verification_pixel_operator_visit_bound"]==measured["pixel_operator_visit_bound_per_sweep"] and
                  measured["command_pixel_operator_visit_bound"]==4*measured["pixel_operator_visit_bound_per_sweep"])
            curated=root/"curated"
            invoke(curated,edition=2)
            refined=json.loads((curated/"campaign.json").read_text())
            check("refined edition is explicit and retains all twenty authorable studies",
                  refined["temporal_campaign_version"]==2 and refined["edition"]==2 and len(refined["works"])==20)
            check("working bound covers retained sources, analyzer, all contact copies and metadata",
                  refined["peak_working_set_bound"]==refined["source_bank_bytes"]+max(w["owned_peak_bytes"] for w in refined["works"]) and
                  all(w["contact_payload_peak_bytes"]==36*40*32*4 and
                      w["postprocess_peak_bytes"]==w["analysis_peak_bytes"]+w["contact_payload_peak_bytes"]+refined["metadata_reserve_bytes"] and
                      w["owned_peak_bytes"]==max(w["export_peak_bytes"],w["postprocess_peak_bytes"]) for w in refined["works"]))
            before=snapshot(curated);invoke(curated,"--verify",edition=2)
            check("refined edition exact replay is read-only",snapshot(curated)==before)
            invoke(curated,"--verify",edition=1,success=False)
            check("editions cannot silently substitute retained provenance",snapshot(curated)==before)
        status="passed"
    except Exception as error:
        status="failed"
        checks.append({"name":"execution","passed":False,"error":str(error)})
    report={"format":"faultmine-temporal-tools-qualification","version":1,"status":status,
            "checks":checks,"commands":commands}
    args.report.parent.mkdir(parents=True,exist_ok=True)
    args.report.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(json.dumps({"status":status,"checks":len(checks),"commands":len(commands),"report":str(args.report)}))
    if status!="passed":
        for check_result in checks:
            if not check_result["passed"]:print(check_result)
        return 1
    return 0
if __name__=="__main__":
    raise SystemExit(main())
