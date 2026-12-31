"""Build English review exhibits from the verified holdout. No scheduling or refitting."""
import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import re
import zipfile

EXAMPLES = Path(__file__).resolve().parent
ROOT = EXAMPLES.parent / "docs" / "step88"
DATA = ROOT / "data"
BUILDS = ("msvc", "gcc")
TESTS = (("primary", "tight", "fast"), ("primary", "capacity", "multi"),
         ("target", "lower", "fast"), ("target", "lower", "multi"))
NAVY, OCHRE, GRAY = "#164769", "#AE4419", "#485564"


def read(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


def csv_text(rows):
    out = io.StringIO()
    writer = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return out.getvalue()


def comparison_index(rows):
    index = {(r["build"], r["group"], r["a"], r["b"]): r for r in rows}
    if len(rows) != len(index):
        raise ValueError("duplicate comparison")
    return index


def scatter_data():
    root = EXAMPLES / "step87"
    manifest = {r["case"]: r for r in read(root / "manifest.csv") if r["primary"] == "1"}
    result = []
    for build in BUILDS:
        added = {r["case"]: int(r["added"]) for r in read(root / build / "opportunities.csv")}
        for r in read(root / build / "cases.csv"):
            key = r["case"]
            if key not in manifest or (r["a"], r["b"]) != ("tight.light.cache", "fast.light.cache"):
                continue
            if r["status"] != "ok" or abs(float(r["a_ns"]) / float(r["b_ns"]) - float(r["ratio"])) > 1e-12:
                raise ValueError(key)
            result.append(dict(build=build, case=key, base=manifest[key]["group"], added=added[key],
                               tight_ns=r["a_ns"], fast_ns=r["b_ns"], ratio=r["ratio"]))
    if len(result) != 240 or len({(r["build"], r["case"]) for r in result}) != 240:
        raise ValueError("incomplete primary comparisons")
    return result


def example_data():
    rows = read(EXAMPLES / "step84" / "local.csv")
    output = []
    # Analytic last-link services from step84_cases.h. Verify against the full trials.
    for case, c in (("local_overload", 2), ("local_tie", 1)):
        match = [r for r in rows if r["case"] == case and r["processor"] == "3" and r["task"] == "3"]
        fast, = [r for r in match if r["method"] == "fast"]
        tight, = [r for r in match if r["method"] == "tight"]
        if (tight["action"] != "evaluated" or int(fast["subwindow"]) != int(c > 1)
                or float(fast["eft_s"]) != 11+c or int(fast["winner"]) != 2+c
                or float(fast["lower_s"]) != 11 or float(fast["incumbent_s"]) != 12):
            raise ValueError("local control changed")
        for task, start, length in (("A", 1, 1), ("B", 7, 2), ("C", 9, c)):
            output.append(dict(case=case, input=task, release=1 if task == "A" else 7,
                               start=start, end=start+length, deadline=10, eft=11+c,
                               winner=int(fast["winner"])))
    return output


def interval_example(plt, rows):
    fig, ax = plt.subplots(figsize=(6.45, 1.85))
    ax.axvspan(7, 10, color="#FCECD8")
    for i, r in enumerate(rows):
        y = 1 - i//3
        start, end = r["start"], r["end"]
        ax.barh(y, end-start, left=start, height=.51, color=NAVY if r["input"] != "C" else OCHRE,
                edgecolor="white", linewidth=.7)
        ax.text((start+end)/2 - (.33 if end == 11 else 0), y, r["input"], color="white", ha="center", va="center", weight="bold")
    ax.text(8.5, 1.53, "3 s available", ha="center", color=OCHRE, weight="bold")
    for i, title in enumerate(("3 s required", "4 s required")):
        ax.text(4.5, i, title, ha="center", va="center", color=GRAY)
    ax.axvline(10, color="#242A30", ls="--", lw=1.2)
    ax.set(yticks=[0, 1], yticklabels=["Tie", "Overload"], xticks=[1, 2, 7, 9, 10, 11],
           xlabel="Planned time on the final link (s)", xlim=(.75, 11.25), ylim=(-.52, 1.85))
    fig.subplots_adjust(left=.12, right=.98, bottom=.28, top=.98)
    return fig


def intervals(plt, index):
    fig, ax = plt.subplots(figsize=(6.45, 2.82))
    ax.axvline(1, color="#404040", ls="--", lw=.9)
    for i, key in enumerate(TESTS):
        for j, (build, color, mark) in enumerate(zip(BUILDS, (NAVY, OCHRE), ("o", "s"))):
            r = index[(build, *key)]
            y = 3-i+.13-.26*j
            ax.plot([float(r["adjusted_low"]), float(r["adjusted_high"])], [y, y],
                    color=color, lw=1.65)
            ax.scatter(float(r["median_ratio"]), y, color=color, marker=mark, s=31,
                       edgecolor="white", lw=.55, zorder=3, label=build.upper() if i == 0 else None)
    ax.set(yticks=[3, 2, 1, 0], yticklabels=[f"{g.title()}    {a} / {b}" for g, a, b in TESTS],
           xlim=(.818, 1.118), ylim=(-.45, 3.45), xlabel="Median time ratio    (right method faster above 1)")
    ax.grid(axis="x", color="#DBE1E7", lw=.55)
    ax.legend(frameon=False, ncol=2, loc="lower left", bbox_to_anchor=(-.04, 1), fontsize=8)
    fig.subplots_adjust(left=.315, right=.984, bottom=.20, top=.88)
    return fig


def scatter(plt, rows):
    fig, axes = plt.subplots(1, 2, figsize=(6.45, 2.52), sharex=True, sharey=True)
    for ax, build in zip(axes, BUILDS):
        part = [r for r in rows if r["build"] == build]
        ax.axhline(1, color=GRAY, ls="--", lw=.9, zorder=1.5)
        for positive, color, mark in ((False, GRAY, "s"), (True, NAVY, "o")):
            points = [r for r in part if bool(r["added"]) == positive]
            ax.scatter([r["added"] for r in points], [float(r["ratio"]) for r in points],
                       s=13, color=color, marker=mark, alpha=.66, lw=0)
        ax.xaxis.set_major_locator(plt.MaxNLocator(nbins=6, integer=True))
        ax.set_title(build.upper(), fontsize=9, loc="left", color=NAVY, weight="bold")
        ax.grid(axis="y", color="#DBE1E7", lw=.48)
    axes[0].set_ylabel("Time ratio, tight / fast")
    fig.text(.55, .04, "Additional exclusions per configuration", ha="center", fontsize=9)
    fig.subplots_adjust(left=.108, bottom=.21, top=.87, right=.985, wspace=.09)
    return fig


def figures(out, local, cases, main):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    plt.rcParams.update({"font.size": 9, "pdf.fonttype": 42, "axes.spines.top": False,
                         "axes.spines.right": False, "axes.spines.left": False,
                         "axes.edgecolor": GRAY, "ytick.major.size": 0, "axes.axisbelow": True})
    out.mkdir(parents=True, exist_ok=True)
    for name, fn, data in (("witness", interval_example, local), ("ratios", intervals, main),
                           ("cases", scatter, cases)):
        fig = fn(plt, data)
        fig.savefig(out / (name+".pdf"), metadata={"CreationDate": None, "ModDate": None})
        fig.savefig(out / (name+".png"), dpi=600)
        plt.close(fig)


def references(entries, source):
    cited = list(dict.fromkeys(k for group in re.findall(r"\\cite\{([^}]+)\}", source)
                               for k in group.split(",")))
    keys = [r["key"] for r in entries]
    if keys != cited:
        raise ValueError(f"reference order/coverage differs: {keys} / {cited}")
    result = []
    for ref in entries:
        body, url = ref["text"].rsplit(" ", 1)
        if not url.startswith("https://") or not re.fullmatch("[A-Z0-9]+", ref["key"]):
            raise ValueError(ref["key"])
        body = re.sub(r"([&#%_$])", r"\\\1", body)
        result.append(r"\bibitem{%s} %s \url{%s}" % (ref["key"], body, url))
    return "\n".join(result)+"\n"


def table(rows):
    return "".join(" & ".join(str(x) for x in row)+r" \\"+"\n" for row in rows)


def ratio(r, prefix="ci"):
    return f"{float(r[prefix+'_low']):.3f}--{float(r[prefix+'_high']):.3f}"


def exhibits(source):
    local, cases = example_data(), scatter_data()
    contrasts = comparison_index(read(DATA / "contrasts.csv"))
    main = comparison_index(read(DATA / "main.csv"))
    tests, exploratory, work = [], [], []
    for key in TESTS:
        for build in BUILDS:
            r = main[build, *key]
            if r != contrasts[build, *key] or r["confirmatory"] != "1":
                raise ValueError("main/contrast rows differ")
            tests.append((key[0].title(), f"{key[1]} / {key[2]}", build.upper(),
                          f"{float(r['median_ratio']):.3f}", ratio(r), ratio(r, "adjusted"),
                          r["worse"]+"/"+r["n"], "yes" if int(r["small_ok"]) else "no"))
    for a, b in (("full", "capacity"), ("full", "fast"), ("full", "multi"),
                 ("tight", "packed"), ("packed", "fast"), ("single", "multi"),
                 ("single", "relax"), ("fast", "multi"), ("shadow", "multi")):
        row = [("Full" if a == "full" else a)+" / "+b]
        for build in BUILDS:
            r = contrasts[build, "primary", a, b]
            row += [f"{float(r['median_ratio']):.3f}", ratio(r)]
        exploratory.append(row)
    for r in read(DATA / "workload.csv"):
        work.append([r["group"].title(), r["n_bases"], r["added_cases"]+"/"+r["n"],
                     *[f"{int(r[k]):,}" for k in ("tight", "fast", "added", "tight_queries", "fast_queries")]])
    entries = json.loads((ROOT / "references.json").read_text(encoding="utf-8"))
    files = {"data/witness.csv": csv_text(local), "data/cases.csv": csv_text(cases),
             "work.tex": table(work), "main.tex": table(tests), "other.tex": table(exploratory),
             "sources.tex": references(entries, source)}
    return files, (local, cases, main)


def archive(path, members):
    with zipfile.ZipFile(path, "w") as z:
        for name, content in members.items():
            info = zipfile.ZipInfo(name)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, content)


def package(out):
    """Separate the editable manuscript and original figures from private author tasks."""
    out.mkdir(parents=True, exist_ok=True)
    stems = ("witness", "ratios", "cases")
    tex = ["paper.tex", "sources.tex", "work.tex", "main.tex", "other.tex",
           *(f"figures/{stem}.pdf" for stem in stems)]
    archive(out / "manuscript.zip", {f: (ROOT / f).read_bytes() for f in tex})
    archive(out / "figures.zip", {s+".png": (ROOT / "figures" / (s+".png")).read_bytes() for s in stems})
    supplements = ["reproduction.md", "supplement.md",
                   *(f"data/{name}.csv" for name in
                     ("main", "contrasts", "gates", "regressions", "workload", "cases", "witness"))]
    archive(out / "supplement.zip", {f: portable(f) for f in supplements})
    notes = ("README.md", "submission.md", "cover_letter.md", "author_form.md", "references.md",
             "evidence.md", "proof_notes.md", "claims.md", "paper.pdf")
    archive(out / "HCDS-Step88-review.zip", {
        **{f: portable(f) for f in notes},
        **{f: (out / f).read_bytes() for f in ("manuscript.zip", "figures.zip", "supplement.zip")}
    })


def portable(name):
    """Link to the public study tree for material outside the standalone review kit."""
    from urllib.parse import urljoin
    content = (ROOT / name).read_bytes()
    if not name.endswith(".md"):
        return content
    base = "https://github.com/ajsjsjjbshshsj/HCDS/blob/codex/step-8-8-pruning-paper/docs/step88/"
    def replace(m):
        href = m.group(1)
        if href.startswith(("#", "https:", "http:")):
            return m.group()
        url = urljoin(base, href)
        if href.rstrip("/").endswith(("data", "step87", "figures")):
            url = url.replace("/blob/", "/tree/")
        return "]("+url+")"
    return re.sub(r"\]\(([^)]+)\)", replace, content.decode("utf-8")).encode("utf-8")


def compare_pdf(path):
    """Compare a clean recompilation with the reviewed pages. Ignore creation timestamps."""
    import pymupdf
    entries = json.loads((ROOT / "references.json").read_text(encoding="utf-8"))
    urls = {r["text"].rsplit(" ", 1)[1] for r in entries}
    with pymupdf.open(ROOT / "paper.pdf") as original, pymupdf.open(path) as new:
        if len(original) != len(new) or not len(new):
            raise ValueError("page count changed")
        found = set()
        for i, (a, b) in enumerate(zip(original, new), 1):
            text = b.get_text()
            if "??" in text or "\ufffd" in text or text != a.get_text():
                raise ValueError(f"unresolved reference or page text changed on {i}")
            if a.get_pixmap().samples != b.get_pixmap().samples:
                raise ValueError(f"render changed on page {i}")
            links = [link["uri"] for link in b.get_links() if "uri" in link]
            found.update(links)
        if not urls <= found:
            raise ValueError(f"missing literature links: {urls-found}")
        print(f"matched {len(new)} pages and {len(urls)} cited links")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="verify checked-in exhibits and PDF fingerprints")
    mode.add_argument("--build", action="store_true", help="regenerate figure data, vector PDFs and TeX inputs")
    mode.add_argument("--package", type=Path, help="write separate review ZIP files to a directory")
    mode.add_argument("--compare-pdf", type=Path, help="check a clean build against reviewed pages")
    args = parser.parse_args()
    source = (ROOT / "paper.tex").read_text(encoding="utf-8")
    files, plot_args = exhibits(source)
    if args.build:
        figures(ROOT / "figures", *plot_args)
    for name, content in files.items():
        path = ROOT / name
        if args.build:
            path.write_text(content, encoding="utf-8", newline="\n")
        elif path.read_text(encoding="utf-8") != content:
            raise ValueError(f"outdated exhibit: {path}")
    inputs = ["paper.tex", *files, "references.json", "data/main.csv", "data/workload.csv",
              "data/regressions.csv", "data/contrasts.csv", "data/gates.csv",
              *(f"figures/{name}.{ext}" for name in ("witness", "ratios", "cases") for ext in ("pdf", "png"))]
    hashes = {}
    for name in sorted(inputs):
        content = (ROOT / name).read_bytes()
        if name.endswith(".pdf"):
            if not content.startswith(b"%PDF"):
                raise ValueError(name)
        elif name.endswith(".png"):
            if not content.startswith(b"\x89PNG"):
                raise ValueError(name)
        else:
            content = content.replace(b"\r\n", b"\n")
        hashes[name] = hashlib.sha256(content).hexdigest()
    lock = ROOT / "exhibits.json"
    if args.build:
        lock.write_text(json.dumps(hashes, indent=2)+"\n", encoding="utf-8", newline="\n")
    elif hashes != json.loads(lock.read_text(encoding="utf-8")):
        raise ValueError("review source or exhibit changed")
    if args.compare_pdf:
        compare_pdf(args.compare_pdf)
    if args.package:
        package(args.package)
    print("Step 8.8: 3 figures, 3 tables, 240 points, 8 confirmatory rows, citations in order")


if __name__ == "__main__":
    main()
