#!/usr/bin/env python3
"""Opt-in offline browser qualification of actual research review packages.

Requires Playwright and a compatible headless Chromium. Package files remain
read-only; screenshots and evidence must be written outside every package.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
from pathlib import Path
import re
import time

REPOSITORY = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "research_review", REPOSITORY / "scripts" / "verify-research-review.py")
REVIEW = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(REVIEW)


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def snapshot(directory):
    return {str(path.relative_to(directory)): (REVIEW.sha(path.read_bytes()), path.stat().st_mtime_ns)
            for path in directory.rglob("*") if path.is_file()}


def visible_fit(page):
    require(page.evaluate("document.documentElement.scrollWidth<=innerWidth"),
            "Page overflows its viewport horizontally")


def loaded_images(page, selector):
    page.wait_for_function("selector=>Array.from(document.querySelectorAll(selector)).every(i=>i.complete&&i.naturalWidth>0)",
                           arg=selector)


def campaign(page, directory, artifacts, mode):
    manifest = json.loads((directory / "campaign.json").read_text())
    before = snapshot(directory)
    items = manifest["items"]
    rule = manifest["intent"].get("intent", manifest["intent"])
    require(rule["mode"] == mode, "Fixture has the wrong search mode")
    anchor = next(item for item in items if item["ordinal"] is None)
    candidates = [item for item in items if item["ordinal"] is not None]
    admitted = [item for item in candidates if item["admissible"]]
    require(admitted, "Fixture needs an admitted non-anchor specimen for comparison")
    selected = max(admitted, key=lambda item: item["distance_total"])
    page.goto((directory / "OPEN-EXPLORATION.html").as_uri())
    page.wait_for_selector("#galleryView .card")
    require(page.locator("#galleryView .card").count() == len(items), "Gallery omitted valid specimens")
    require(not page.locator("#notice").is_visible(), "Valid manifest produced a warning")
    policy = page.locator("#intentSummary").inner_text()
    require("Gene family: " + manifest["intent"]["family"] in policy, "Declared gene family is hidden")
    if mode == "neighbour":
        require(str(rule["maximum_distance"]) in policy and "Seek nearby" in policy,
                "Neighbourhood policy or maximum distance is hidden")
    else:
        require("Explore distinct cells" in policy, "Coverage policy is hidden")
    page.locator('[data-item="' + selected["ordinal"] + '"] .card-top').click()
    page.get_by_role("button", name="Pin B", exact=True).click()
    page.get_by_role("button", name="Compare A / B", exact=True).click()
    loaded_images(page, ".compare-pair img")
    components, total = REVIEW.descriptor_distance(anchor["descriptor"], selected["descriptor"],
                                                   rule["weights"], anchor["axes"][6] is not None)
    require("Weighted total " + str(total) in page.locator("#compareView").inner_text(),
            "Browser A/B comparison differs from independent integer descriptor distance")
    page.get_by_role("slider").fill("23")
    require("77%" in page.locator(".wipe-top").get_attribute("style"), "A/B wipe did not move")
    visible_fit(page)
    page.screenshot(path=str(artifacts / (mode + "-comparison.png")), full_page=True)
    page.locator("#compareView .compare-pair").screenshot(path=str(artifacts / (mode + "-specimen-pair.png")))

    page.get_by_role("button", name="Normalized source", exact=True).click()
    loaded_images(page, "#sourceView img")
    require(page.locator("#sourceView .compare-pair img").first.get_attribute("src") == "source.bmp" and
            page.locator("#sourceView .compare-pair img").last.get_attribute("src") == selected["stem"] + ".bmp",
            "Source view does not compare exact input and selected output")
    require(manifest["source_identity"] in page.locator("#sourceView").inner_text(), "Source identity is hidden")
    for position in (0, 37, 100):
        page.get_by_role("slider").fill(str(position))
        require(str(100 - position) + "%" in page.locator("#sourceView .wipe-top").get_attribute("style"),
                "Source wipe endpoint or intermediate position differs")
    page.get_by_role("slider").fill("50")
    visible_fit(page)
    page.screenshot(path=str(artifacts / (mode + "-source.png")), full_page=True)

    page.get_by_role("button", name="Coverage archive", exact=True).click()
    occupied = len({tuple(item["cell"]) for item in items if item["representative"]})
    require(page.locator(".archive-grid .cell:not([disabled])").count() == occupied,
            "Browser archive occupancy differs from retained manifest")
    page.get_by_role("button", name="Show full grid", exact=True).click()
    require(page.locator(".archive-grid .cell").count() == manifest["grid"]["x_bins"] * manifest["grid"]["y_bins"],
            "Full archive view changed declared grid dimensions")
    page.get_by_role("button", name="Focus occupied cells", exact=True).click()
    page.locator(".archive-grid .cell:not([disabled])").first.click()
    require(page.locator(".cell-members .cell-member").count() > 0, "Cell retained members are inaccessible")
    page.screenshot(path=str(artifacts / (mode + "-archive.png")), full_page=True)
    page.get_by_role("button", name="Lineage", exact=True).click()
    require(page.locator(".lineage-node").count() == len(items), "Lineage omitted evaluated specimens")
    page.locator(".parent-jump").last.click()
    page.get_by_role("button", name="Gallery", exact=True).click()
    page.locator("#scope").select_option("admitted")
    require(page.locator("#galleryView .card").count() == sum(item["admissible"] for item in items),
            "Admission filter differs from the declared constraints")
    page.locator("#scope").select_option("rejected")
    require(page.locator("#galleryView .card").count() == sum(not item["admissible"] for item in items),
            "Rejected filter differs from the declared constraints")
    page.locator("#scope").select_option("all")
    page.locator('[data-item="' + selected["ordinal"] + '"] .card-top').click()
    page.get_by_role("button", name="☆ Keep favourite", exact=True).click()
    with page.expect_download() as pending:
        page.get_by_role("button", name="Export review choices", exact=True).click()
    choices = json.loads(Path(pending.value.path()).read_text())
    require(any(item["ordinal"] == selected["ordinal"] for item in choices["favourites"]) and
            choices["campaign_identity"] == manifest["campaign_identity"], "Choice export lost exact specimen provenance")
    page.reload()
    page.wait_for_selector("#galleryView .card")
    page.locator("#scope").select_option("favourites")
    require(page.locator("#galleryView .card").count() == 1, "Local favourite did not persist")
    page.locator("#scope").select_option("all")
    page.set_viewport_size({"width": 390, "height": 844})
    page.get_by_role("button", name="Normalized source", exact=True).click()
    loaded_images(page, "#sourceView img")
    visible_fit(page)
    page.screenshot(path=str(artifacts / (mode + "-source-mobile.png")), full_page=True)
    require(snapshot(directory) == before, "Browser review changed canonical package files")
    return {"mode": mode, "campaign_identity": manifest["campaign_identity"],
            "manifest_sha256": REVIEW.sha((directory / "campaign.json").read_bytes()),
            "source_identity": manifest["source_identity"], "candidate_count": len(candidates),
            "admitted_candidates": len(admitted), "occupied_cells": occupied,
            "maximum_distance": rule["maximum_distance"], "selected_ordinal": selected["ordinal"],
            "selected_genome_identity": selected["genome_identity"], "selected_pixel_identity": selected["pixel_identity"],
            "comparison_distance_components": components, "comparison_weighted_total": total,
            "checks": ["visible search intent", "exact A/B distance", "A/B wipe", "normalized source image/identity/wipe",
                       "fixed archive and retained members", "lineage parents", "admission filters", "local favourites",
                       "provenance choice export", "desktop/mobile no horizontal overflow", "package files unchanged"]}


def score(page, directory, artifacts, name):
    manifest = json.loads((directory / "frames.json").read_text())
    definition = json.loads((directory / "piece.fmscore").read_text())
    before = snapshot(directory)
    page.goto((directory / "OPEN-SCORE.html").as_uri())
    loaded_images(page, "#picture")
    require(not page.locator("#error").inner_text(), "Valid score could not open")
    require(page.locator("#play").get_attribute("aria-pressed") == "false", "Player started automatically")
    first = manifest["frames"][0]["receipt"]["frame_index"]
    page.locator("#fps").select_option("24")
    page.locator("#play").click()
    page.wait_for_function("first=>Number(document.getElementById('seek').value)>first", arg=first)
    page.locator("#play").click()
    paused = page.locator("#seek").input_value()
    page.wait_for_timeout(150)
    require(page.locator("#seek").input_value() == paused, "Pause did not hold the semantic frame")
    for item in manifest["frames"]:
        frame = item["receipt"]["frame_index"]
        page.locator("#seek").fill(str(frame))
        page.wait_for_function("file=>document.getElementById('picture').getAttribute('src')===file", arg=item["file"])
        loaded_images(page, "#picture")
        require(json.loads(page.locator("#receipt").text_content()) == item["receipt"], "Slider receipt differs")
        require(page.locator("#currentSourceIdentity").inner_text() == item["receipt"]["source_identity"] and
                page.locator("#currentSourceLink").get_attribute("href") ==
                "sources/" + item["receipt"]["source_identity"] + ".bmp", "Current source provenance did not follow frame")
    for element, key in (("keys", "keyframes"), ("cuts", "source_cues"), ("resets", "reset_cues")):
        buttons = page.locator("#" + element + " button")
        require(buttons.count() == len(definition[key]), "Authored cue count differs")
        for index in range(buttons.count()):
            button = buttons.nth(index)
            if button.is_enabled():
                expected = button.inner_text().split(" · ")[0]
                button.click()
                require(page.locator("#seek").input_value() == expected, "Cue jump changed its frame address")
    page.locator("#source").click()
    current = json.loads(page.locator("#receipt").text_content())
    loaded_images(page, "#picture")
    require(page.locator("#picture").get_attribute("src") == "sources/" + current["source_identity"] + ".bmp",
            "Source toggle showed another image")
    page.locator("#source").click()
    provenance = manifest.get("source_provenance")
    if provenance:
        require(page.locator('#sourceProvenance a[href="source-provenance.json"]').count() == 1,
                "Generated source ledger download is hidden")
        page.locator("#sourceOrigins summary").click()
        originals = page.locator(".source-origin img")
        require(originals.count() == len(provenance["origins"]), "Generated originals were omitted")
        for index in range(originals.count()):
            originals.nth(index).scroll_into_view_if_needed()
        loaded_images(page, ".source-origin img")
        require(provenance["identity"] in page.locator("#sourceOrigins").inner_text(), "Ledger identity is hidden")
    else:
        require(page.locator("#sourceOrigins").count() == 0, "Unrelated provenance appeared for normalized inputs")
    trajectory = manifest.get("trajectory")
    if trajectory:
        require(page.locator('#reconstructionLinks a[href="piece.trajectory.json"]').count() == 1 and
                trajectory["identity"] in page.locator("#identity").inner_text(),
                "Trajectory derivation download or identity is hidden")
    links = page.locator(".links a,.source-origin").evaluate_all("items=>items.map(a=>a.getAttribute('href'))")
    require(all((directory / path).is_file() for path in links), "A reconstruction or source download is missing")
    page.locator("#seek").fill(str(manifest["frames"][len(manifest["frames"]) // 2]["receipt"]["frame_index"]))
    visible_fit(page)
    page.screenshot(path=str(artifacts / (name + "-desktop.png")), full_page=True)
    page.set_viewport_size({"width": 390, "height": 844})
    visible_fit(page)
    page.screenshot(path=str(artifacts / (name + "-mobile.png")), full_page=True)
    require(snapshot(directory) == before, "Browser playback changed package files")
    html = (directory / "OPEN-SCORE.html").read_text()
    base_provenance = {"identity": "0" * 64, "ledger_file": "source-provenance.json",
                       "origins": [{"identity": "1" * 64, "file": "origins/" + "1" * 64 + ".bmp"}]}
    invalid = []
    for kind in ("ledger-path", "origin-path", "origin-type", "duplicate-origin", "trajectory-path"):
        changed = json.loads(json.dumps(manifest))
        changed["source_provenance"] = json.loads(json.dumps(base_provenance))
        if kind == "ledger-path":
            changed["source_provenance"]["ledger_file"] = "../source-provenance.json"
        elif kind == "origin-path":
            changed["source_provenance"]["origins"][0]["file"] = "https://example.invalid/original.bmp"
        elif kind == "origin-type":
            changed["source_provenance"]["origins"][0]["identity"] = ["1" * 64]
        elif kind == "duplicate-origin":
            changed["source_provenance"]["origins"] *= 2
        else:
            changed["trajectory"] = {"identity": "2" * 64, "file": "../piece.trajectory.json"}
        embedded = json.dumps(changed, separators=(",", ":")).replace("&", "\\u0026").replace("<", "\\u003c").replace(">", "\\u003e")
        altered = re.sub(r'(<script type="application/json" id="manifest">).*?(</script>)',
                         lambda match: match.group(1) + embedded + match.group(2), html, count=1, flags=re.S)
        page.set_content(altered)
        require("Cannot open this score review" in page.locator("#error").inner_text(),
                "Malformed presentation metadata was not rejected: " + kind)
        invalid.append(kind)
    return {"score_identity": manifest["score_identity"], "frames_checked": len(manifest["frames"]),
            "manifest_sha256": REVIEW.sha((directory / "frames.json").read_bytes()),
            "source_provenance_identity": provenance["identity"] if provenance else None,
            "generated_originals": len(provenance["origins"]) if provenance else 0,
            "trajectory_identity": trajectory["identity"] if trajectory else None,
            "invalid_metadata_rejected": invalid,
            "checks": ["no autoplay", "play/pause", "every semantic frame and exact receipt",
                       "source download/identity follows selected frame", "key/cut/reset jumps", "source toggle",
                       "available provenance ledger/original images", "available trajectory derivation link",
                       "all downloads exist", "desktop/mobile no horizontal overflow", "package files unchanged"]}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--coverage", type=Path, required=True)
    parser.add_argument("--neighbour", type=Path, required=True)
    parser.add_argument("--score", type=Path, required=True)
    parser.add_argument("--trajectory", type=Path)
    parser.add_argument("--chromium", type=Path)
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args(argv)
    started = time.monotonic()
    results, errors, network = {}, [], []
    status = "PASS"
    packages = {name: path.resolve() for name, path in (("coverage", args.coverage),
                ("neighbour", args.neighbour), ("score", args.score), ("trajectory", args.trajectory)) if path}
    for directory in packages.values():
        require(not args.artifacts.resolve().is_relative_to(directory) and
                not args.report.resolve().is_relative_to(directory), "Keep browser evidence outside immutable packages")
    args.artifacts.mkdir(parents=True, exist_ok=True)
    try:
        from playwright.sync_api import sync_playwright
        with sync_playwright() as playwright:
            launch = {"headless": True, "args": ["--no-sandbox", "--disable-gpu", "--renderer-process-limit=1"]}
            if args.chromium:
                launch["executable_path"] = str(args.chromium)
            browser = playwright.chromium.launch(**launch)
            for name, directory in packages.items():
                page = browser.new_page(viewport={"width": 1440, "height": 1000}, accept_downloads=True)
                page.on("pageerror", lambda error: errors.append(str(error)))
                page.on("request", lambda request: network.append(request.url) if request.url.startswith(("http:", "https:")) else None)
                page.route(re.compile(r"https?://.*"), lambda route: route.abort())
                try:
                    results[name] = (campaign(page, directory, args.artifacts, name) if name in ("coverage", "neighbour")
                                     else score(page, directory, args.artifacts, name))
                    results[name]["status"] = "PASS"
                except Exception as error:
                    status = "FAIL"
                    results[name] = {"status": "FAIL", "error": str(error)}
                page.close()
            browser.close()
        if errors or network:
            status = "FAIL"
    except Exception as error:
        status = "FAIL"
        errors.append(str(error))
    report = {"browser_qualification_version": 1, "status": status, "results": results,
              "javascript_errors": errors, "external_requests": network,
              "viewports": [[1440, 1000], [390, 844]], "owner_visual_acceptance": False,
              "elapsed_seconds": round(time.monotonic() - started, 3),
              "navigator_header_sha256": REVIEW.sha((REPOSITORY / "src/tools/exploration_navigator.hpp").read_bytes()),
              "score_player_header_sha256": REVIEW.sha((REPOSITORY / "src/tools/score_player_html.hpp").read_bytes()),
              "test_script_sha256": REVIEW.sha(Path(__file__).read_bytes())}
    report["screenshots"] = {path.name: {"sha256": REVIEW.sha(path.read_bytes()), "bytes": path.stat().st_size}
                             for path in sorted(args.artifacts.glob("*.png"))}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if status == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
