#!/usr/bin/env bash
set -euo pipefail
cd /workspaces/lois
[ "$(git branch --show-current)" = "website-overhaul" ] || { echo "Switch to website-overhaul first."; exit 1; }
for f in web/index.html web/interpreter.html web/tutorial.html web/reviews.html web/style.css web/download.html web/tutorial.md web/robots.txt web/sitemap.xml web/favicon.svg .github/workflows/build-windows-package.yml; do
  [ -z "$(git status --short -- "$f")" ] || { echo "Refusing to overwrite modified file: $f"; exit 1; }
done

cat > web/index.html <<'EOF'
<!doctype html>
<html lang="en"><head>
<title>LOIS Programming Language — Language Orienting ItSelf</title>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Meet LOIS (Language Orienting ItSelf), an experimental, tutorial manual-inspired programming language focused on readable syntax. Try it online, learn the language, or download LOIS for Windows.">
<meta name="robots" content="index,follow"><link rel="canonical" href="https://viral-code-x.github.io/lois/">
<link rel="icon" href="favicon.svg" type="image/svg+xml"><link rel="stylesheet" href="style.css">
<meta property="og:type" content="website"><meta property="og:site_name" content="LOIS Programming Language">
<meta property="og:title" content="LOIS Programming Language — Language Orienting ItSelf">
<meta property="og:description" content="An experimental programming language exploring readable, approachable syntax.">
<meta property="og:url" content="https://viral-code-x.github.io/lois/">
<script type="application/ld+json">
{"@context":"https://schema.org","@graph":[{"@type":"WebSite","url":"https://viral-code-x.github.io/lois/","name":"LOIS Programming Language"},{"@type":"SoftwareSourceCode","name":"LOIS","alternateName":["Language Orienting ItSelf","LOIS programming language"],"description":"An experimental, tutorial manual-inspired programming language designed to make programming more approachable and readable.","codeRepository":"https://github.com/viral-code-x/lois","programmingLanguage":"LOIS","url":"https://viral-code-x.github.io/lois/"}]}
</script></head><body>
<nav class="site-nav"><a class="logo" href="index.html">LOIS<span>.</span></a><div class="nav-links">
<a href="index.html">Home</a><a href="interpreter.html">Try Online</a><a href="download.html">Download</a><a href="tutorial.html">Tutorial</a><a href="reviews.html">Reviews</a><a href="https://github.com/viral-code-x/lois">GitHub ↗</a></div></nav>
<main>
<section class="home-hero"><div><p class="eyebrow">A programming language with a different perspective</p><h1>Meet <em>LOIS</em>.</h1>
<p class="lead"><strong>Language Orienting ItSelf</strong> is an experimental, tutorial manual-inspired programming language exploring a simple idea: make the fundamentals of programming easier to recognise and understand.</p>
<p class="actions"><a class="button" href="interpreter.html">Try LOIS Online</a><a class="button secondary" href="tutorial.html">Read the Tutorial</a></p><p class="muted">Open-source project · Windows download · Browser interpreter</p></div>
<div class="code-card"><small>hello.is</small><pre>name is "World"
output is "Hello " name

repeat 3
then output is "LOIS"</pre><hr><small>OUTPUT</small><pre>Hello World
LOIS
LOIS
LOIS</pre></div></section>
<section class="content-section"><p class="eyebrow">THE IDEA</p><h2>Programming should be easier to read.</h2>
<p>Most programming languages have their own conventions and vocabulary. LOIS explores another approach: use familiar words and explicit connections so a person can more easily recognise what a statement is doing.</p>
<p>It is not designed to replace Python, Lua, or other established languages. It is an independent experiment in readable programming syntax.</p></section>
<section class="content-section"><p class="eyebrow">GET STARTED</p><h2>Choose where to begin.</h2><div class="cards">
<a class="card" href="interpreter.html"><h3>Try it online</h3><p>Write and run LOIS code directly in your browser.</p>Open interpreter →</a>
<a class="card" href="download.html"><h3>Download LOIS</h3><p>Install the standalone Windows interpreter and run .is files.</p>Get Windows package →</a>
<a class="card" href="tutorial.html"><h3>Learn the language</h3><p>Read the full manual, examples, capabilities, and limitations.</p>Read tutorial →</a>
</div></section>
<section class="content-section"><h2>Explore how LOIS is built.</h2><p>Read the source code, report a bug, or follow development.</p><a class="button secondary" href="https://github.com/viral-code-x/lois">View the LOIS repository ↗</a></section>
</main><footer>LOIS — Language Orienting ItSelf · Experimental programming language · Open source</footer></body></html>
EOF

cat > web/interpreter.html <<'EOF'
<!doctype html><html lang="en"><head><title>Try LOIS Online — Browser Interpreter</title>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Run LOIS programming language code in your browser with the official online interpreter. Explore Language Orienting ItSelf without installing anything.">
<meta name="robots" content="index,follow"><link rel="canonical" href="https://viral-code-x.github.io/lois/interpreter.html"><link rel="icon" href="favicon.svg"><link rel="stylesheet" href="style.css">
<meta property="og:title" content="Try LOIS Online — LOIS Programming Language"><meta property="og:description" content="Write and run LOIS code directly in your browser."></head><body>
<nav class="site-nav"><a class="logo" href="index.html">LOIS<span>.</span></a><div class="nav-links"><a href="index.html">Home</a><a href="interpreter.html">Try Online</a><a href="download.html">Download</a><a href="tutorial.html">Tutorial</a><a href="reviews.html">Reviews</a><a href="https://github.com/viral-code-x/lois">GitHub ↗</a></div></nav>
<main class="interpreter-page"><header><p class="eyebrow">LOIS / ONLINE</p><h1>Try LOIS in your browser.</h1><p>Write LOIS code, run it, and see the output. No local installation is required.</p><p><a href="tutorial.html">Read the tutorial</a> · <a href="download.html">Download Windows version</a></p></header>
<section class="interpreter"><div class="panel"><div class="panel-header"><span>CODE · .is</span><button id="run" disabled>Run</button></div><textarea id="code" spellcheck="false">name is "LOIS"
output is "Hello " name

repeat 3
then output is "Welcome"</textarea></div>
<div class="panel terminal-panel"><div class="panel-header"><span>TERMINAL</span></div><div id="terminal" class="terminal"><pre id="output"></pre><div id="input-area" hidden><span id="terminal-prompt">&gt;</span><input id="console-input" type="text" autocomplete="off" spellcheck="false"></div></div></div></section>
<p class="muted">For local Windows use, visit the <a href="download.html">download page</a>.</p></main>
<script src="lois.js"></script><script src="interpreter.js"></script></body></html>
EOF

cat > web/tutorial.html <<'EOF'
<!doctype html><html lang="en"><head><title>LOIS Tutorial &amp; Documentation — Language Orienting ItSelf</title>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Learn the LOIS programming language with the official tutorial and reference manual: syntax, variables, input, output, maths, sets, conditions, loops, and functions.">
<meta name="robots" content="index,follow"><link rel="canonical" href="https://viral-code-x.github.io/lois/tutorial.html"><link rel="icon" href="favicon.svg"><link rel="stylesheet" href="style.css">
<meta property="og:title" content="LOIS Tutorial & Documentation"><meta property="og:description" content="The official LOIS programming language tutorial and reference manual."></head><body>
<nav class="site-nav"><a class="logo" href="index.html">LOIS<span>.</span></a><div class="nav-links"><a href="index.html">Home</a><a href="interpreter.html">Try Online</a><a href="download.html">Download</a><a href="tutorial.html">Tutorial</a><a href="reviews.html">Reviews</a><a href="https://github.com/viral-code-x/lois">GitHub ↗</a></div></nav>
<main class="tutorial-page"><header><p class="eyebrow">DOCUMENTATION / README</p><h1>The LOIS tutorial.</h1><p>The complete language guide, synchronized with the project's root README.</p><p><a href="https://github.com/viral-code-x/lois/blob/main/README.md">View README on GitHub ↗</a></p></header><article id="tutorial-content">Loading the official LOIS README…</article></main>
<script src="https://cdn.jsdelivr.net/npm/marked/marked.min.js"></script><script>
(async()=>{const el=document.getElementById("tutorial-content");try{const r=await fetch("tutorial.md");if(!r.ok)throw Error("tutorial.md could not be loaded");const md=await r.text();if(!window.marked)throw Error("Markdown renderer unavailable");el.innerHTML=window.marked.parse(md,{gfm:true});}catch(e){el.innerHTML='<p>Could not load the manual. <a href="tutorial.md">Open tutorial.md</a> or <a href="https://github.com/viral-code-x/lois/blob/main/README.md">read it on GitHub</a>.</p>';console.error(e);}})();
</script></body></html>
EOF

cat > web/download.html <<'EOF'
<!doctype html><html lang="en"><head><title>Download LOIS for Windows — Official Installer</title>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Download the official LOIS programming language package for Windows x64. Includes the interpreter, installer, .is file association, and uninstaller.">
<meta name="robots" content="index,follow"><link rel="canonical" href="https://viral-code-x.github.io/lois/download.html"><link rel="icon" href="favicon.svg"><link rel="stylesheet" href="style.css">
<meta property="og:title" content="Download LOIS for Windows"><meta property="og:description" content="Install the standalone LOIS interpreter on Windows x64."></head><body>
<nav class="site-nav"><a class="logo" href="index.html">LOIS<span>.</span></a><div class="nav-links"><a href="index.html">Home</a><a href="interpreter.html">Try Online</a><a href="download.html">Download</a><a href="tutorial.html">Tutorial</a><a href="reviews.html">Reviews</a><a href="https://github.com/viral-code-x/lois">GitHub ↗</a></div></nav>
<main class="download-page"><header><p class="eyebrow">LOIS / WINDOWS</p><h1>Take LOIS to your desktop.</h1><p>Install the standalone LOIS interpreter on Windows and run .is programs from PowerShell or Command Prompt.</p>
<a class="button" href="https://github.com/viral-code-x/lois/releases/latest/download/LOIS-Windows-x64.zip">Download LOIS for Windows x64 ↓</a><p class="muted">ZIP package · Windows 10/11 x64 · Free and open source</p></header>
<section class="content-section"><h2>Install in a few steps.</h2><ol><li>Download the ZIP package.</li><li>Extract the ZIP folder.</li><li>Run <code>install.bat</code> and follow the editor selection prompt.</li><li>Reopen PowerShell or Command Prompt.</li></ol><p>Run a program with:</p><pre><code>lois hello.is</code></pre></section>
<section class="content-section"><h2>Included and supported</h2><p>The package includes the interpreter, LOIS file icon, installer, uninstaller, and a short guide.</p><p>Double-clicking an .is file opens its source code in your selected editor; it does not execute the program.</p><p>To uninstall, run <code>uninstall.bat</code> from the extracted package.</p><p>The current standalone package targets Windows x64. See the <a href="https://github.com/viral-code-x/lois">GitHub repository</a> for source code.</p></section></main><footer>LOIS — Language Orienting ItSelf</footer></body></html>
EOF

cat > web/reviews.html <<'EOF'
<!doctype html><html lang="en"><head><title>LOIS Reviews &amp; Feedback — Programming Language</title>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Share feedback about LOIS (Language Orienting ItSelf), the experimental readable programming language. Help improve the project.">
<meta name="robots" content="index,follow"><link rel="canonical" href="https://viral-code-x.github.io/lois/reviews.html"><link rel="icon" href="favicon.svg"><link rel="stylesheet" href="style.css"></head><body>
<nav class="site-nav"><a class="logo" href="index.html">LOIS<span>.</span></a><div class="nav-links"><a href="index.html">Home</a><a href="interpreter.html">Try Online</a><a href="download.html">Download</a><a href="tutorial.html">Tutorial</a><a href="reviews.html">Reviews</a><a href="https://github.com/viral-code-x/lois">GitHub ↗</a></div></nav>
<main class="reviews-page"><header><p class="eyebrow">COMMUNITY / FEEDBACK</p><h1>Reviews &amp; feedback.</h1><p>Tell us what works, what feels confusing, and what should improve in LOIS.</p></header>
<form id="review-form"><textarea id="review" maxlength="1000" placeholder="Write your review..." required></textarea><button type="submit" class="button" id="submit-review">Submit feedback</button><p id="review-status" aria-live="polite"></p></form><div id="reviews"><p>Loading reviews...</p></div></main><footer>LOIS — Language Orienting ItSelf</footer><script src="reviews.js"></script></body></html>
EOF

cp README.md web/tutorial.md

cat > web/robots.txt <<'EOF'
User-agent: *
Allow: /
Sitemap: https://viral-code-x.github.io/lois/sitemap.xml
EOF
cat > web/sitemap.xml <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
<url><loc>https://viral-code-x.github.io/lois/</loc><priority>1.0</priority></url>
<url><loc>https://viral-code-x.github.io/lois/interpreter.html</loc><priority>0.8</priority></url>
<url><loc>https://viral-code-x.github.io/lois/download.html</loc><priority>0.9</priority></url>
<url><loc>https://viral-code-x.github.io/lois/tutorial.html</loc><priority>0.9</priority></url>
<url><loc>https://viral-code-x.github.io/lois/reviews.html</loc><priority>0.5</priority></url>
</urlset>
EOF
cat > web/favicon.svg <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="14" fill="#101214"/><path d="M17 16h30v7H25v7h18v7H25v7h22v7H17z" fill="#d8ff65"/></svg>
EOF

cat >> web/style.css <<'EOF'

/* LOIS website refresh */
:root{--ink:#f4f3ef;--muted:#a9aaa8;--line:rgba(255,255,255,.13);--panel:#151719;--accent:#d8ff65;--page:#0b0d0e}
body{background:var(--page);color:var(--ink);font-family:Inter,system-ui,sans-serif}a{color:inherit}
.site-nav{position:sticky;top:0;z-index:20;min-height:70px;height:auto;padding:14px clamp(18px,5vw,70px);background:rgba(11,13,14,.95);border-bottom:1px solid var(--line)}
.logo{color:var(--ink);font-size:25px}.logo span,.hero em{color:var(--accent)}.nav-links{align-items:center;gap:clamp(10px,2vw,25px);flex-wrap:wrap}.nav-links a{color:#ccc;font-size:13px;text-decoration:none}.nav-links a:hover{color:var(--accent)}
.home-hero{max-width:1180px;min-height:600px;margin:auto;padding:90px 25px;display:grid;grid-template-columns:1fr .8fr;gap:55px;align-items:center}
.eyebrow{color:var(--accent);font-size:11px;font-weight:bold;letter-spacing:2px;text-transform:uppercase}
.home-hero h1{font-size:clamp(60px,9vw,105px);line-height:1;margin:18px 0;letter-spacing:-5px}.lead{max-width:650px;color:#c5c7c1;font-size:19px;line-height:1.7}
.actions{display:flex;gap:12px;flex-wrap:wrap;margin:28px 0}.button{display:inline-block;padding:13px 19px;border:1px solid var(--accent);border-radius:6px;background:var(--accent);color:#10130b;font-weight:bold;text-decoration:none}.button.secondary{background:transparent;color:var(--ink);border-color:var(--line)}
.muted{color:var(--muted);font-size:13px;line-height:1.7}.code-card,.card{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:24px}.code-card small{color:var(--accent);font-size:10px;letter-spacing:1.5px}.code-card pre{white-space:pre-wrap;color:#eee;font:14px/1.8 ui-monospace,monospace}.code-card hr{border:0;border-top:1px solid var(--line)}
.content-section{max-width:1120px;margin:0 auto;padding:65px 25px;border-top:1px solid var(--line)}.content-section h2{font-size:clamp(30px,4vw,45px);letter-spacing:-1.5px}.content-section p,.content-section li{max-width:800px;color:#c3c5c0;line-height:1.8}
.cards{display:grid;grid-template-columns:repeat(3,1fr);gap:14px;margin-top:28px}.card{text-decoration:none}.card:hover{border-color:var(--accent)}.card h3{font-size:21px}.card p{color:var(--muted);font-size:14px;line-height:1.7}
footer{padding:28px 5vw;border-top:1px solid var(--line);color:var(--muted);font-size:12px}
.interpreter-page,.download-page,.reviews-page,.tutorial-page{max-width:1180px;margin:auto;padding:60px 24px 90px}.interpreter-page h1,.download-page h1,.reviews-page h1,.tutorial-page h1{font-size:clamp(38px,6vw,64px);letter-spacing:-2px}.interpreter-page header p,.download-page header p,.reviews-page header p,.tutorial-page header p{color:#bbb;line-height:1.7}
.panel{background:#141718;border:1px solid var(--line);border-radius:9px}.panel-header{background:#1a1e1f;color:#eee;border-bottom:1px solid var(--line)}.panel-header button{background:var(--accent);color:#10130b;font-weight:bold}
#code{background:#101314;color:#f4f3ef} .terminal{background:#080a0b;color:#eee}#console-input{color:white}
#review{background:#141718;color:white;border:1px solid var(--line)}.review{background:var(--panel);border-color:var(--line)}
.tutorial-page article{max-width:850px;margin:35px auto;color:#ddd;line-height:1.8}.tutorial-page article h2{margin-top:40px;padding-bottom:8px;border-bottom:1px solid var(--line)}.tutorial-page article pre,.download-page pre{overflow:auto;padding:18px;background:#07090a;border:1px solid var(--line);border-radius:8px;color:#eee}.tutorial-page article code,.download-page code{font-family:ui-monospace,monospace;color:var(--accent)}.tutorial-page article a,.download-page a:not(.button){color:var(--accent)}
@media(max-width:800px){.home-hero{grid-template-columns:1fr;padding:55px 20px}.cards{grid-template-columns:1fr}.site-nav{align-items:flex-start;flex-direction:column;gap:12px}.nav-links{display:flex}.content-section{padding:45px 20px}}
EOF

cat > .github/workflows/build-windows-package.yml <<'EOF'
name: Build LOIS Windows Package

on:
  workflow_dispatch:
    inputs:
      publish_release:
        description: Publish the ZIP as a public GitHub Release asset
        required: true
        default: false
        type: boolean
      release_tag:
        description: Release tag to create
        required: true
        default: v0.1.0-demo
        type: string
  push:
    branches: [main, website-overhaul]
    paths:
      - "src/**"
      - "CMakeLists.txt"
      - "LOIS LOGO.png"
      - "packaging/windows/**"
      - ".github/workflows/build-windows-package.yml"

permissions:
  contents: write

jobs:
  build-windows:
    name: Build and Package LOIS for Windows
    runs-on: windows-2022
    steps:
      - name: Checkout repository
        uses: actions/checkout@v4
      - name: Set up MinGW-w64
        uses: msys2/setup-msys2@v2
        with:
          msystem: MINGW64
          update: true
          install: >-
            mingw-w64-x86_64-gcc
            mingw-w64-x86_64-cmake
            mingw-w64-x86_64-ninja
      - name: Configure LOIS
        shell: msys2 {0}
        run: |
          cmake -S . -B build -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_EXE_LINKER_FLAGS="-static"
      - name: Compile LOIS
        shell: msys2 {0}
        run: cmake --build build --parallel
      - name: Test Windows interpreter
        shell: pwsh
        run: |
          @'
          output is LOIS_WINDOWS_PACKAGE_OK
          '@ | Set-Content -Encoding ascii package-test.is
          $result = & ".\build\lois.exe" ".\package-test.is" 2>&1
          $exitCode = $LASTEXITCODE
          Write-Host ($result | Out-String)
          if ($exitCode -ne 0) { throw "LOIS exited with code $exitCode" }
          if (($result | Out-String) -notmatch "LOIS_WINDOWS_PACKAGE_OK") { throw "LOIS smoke test failed." }
      - name: Set up Python
        uses: actions/setup-python@v5
        with:
          python-version: "3.12"
      - name: Generate Windows icon
        shell: pwsh
        run: |
          python -m pip install Pillow
          @'
          from PIL import Image
          image = Image.open("LOIS LOGO.png").convert("RGBA")
          image.save("LOIS.ico", format="ICO", sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
          '@ | Set-Content -Encoding utf8 create_icon.py
          python create_icon.py
          if (-not (Test-Path "LOIS.ico")) { throw "Icon generation failed." }
      - name: Assemble Windows ZIP
        shell: pwsh
        run: |
          $package = "dist/LOIS-Windows-x64"
          New-Item -ItemType Directory -Force -Path $package | Out-Null
          Copy-Item "build/lois.exe" "$package/lois.exe"
          Copy-Item "LOIS.ico" "$package/LOIS.ico"
          Copy-Item "packaging/windows/install.ps1" "$package/install.ps1"
          Copy-Item "packaging/windows/uninstall.ps1" "$package/uninstall.ps1"
          Copy-Item "packaging/windows/install.bat" "$package/install.bat"
          Copy-Item "packaging/windows/uninstall.bat" "$package/uninstall.bat"
          Copy-Item "packaging/windows/README.txt" "$package/README.txt"
          Compress-Archive -Path "$package/*" -DestinationPath "dist/LOIS-Windows-x64.zip" -CompressionLevel Optimal
          Get-Item "dist/LOIS-Windows-x64.zip" | Select-Object Name, Length
      - name: Upload Windows ZIP artifact
        uses: actions/upload-artifact@v4
        with:
          name: LOIS-Windows-x64
          path: dist/LOIS-Windows-x64.zip
          if-no-files-found: error
          retention-days: 30
      - name: Publish ZIP as a GitHub Release asset
        if: github.event_name == 'workflow_dispatch' && inputs.publish_release
        uses: softprops/action-gh-release@v2
        with:
          tag_name: ${{ inputs.release_tag }}
          name: LOIS Demo ${{ inputs.release_tag }}
          body: |
            Official LOIS Windows x64 package.
            Download LOIS-Windows-x64.zip, extract it, and run install.bat.
          files: dist/LOIS-Windows-x64.zip
          make_latest: true
        env:
          GITHUB_TOKEN: ${{ secrets.GITHUB_TOKEN }}
EOF

echo "Website files prepared. Review before committing:"
git status --short
git diff --stat
echo "README.md was copied verbatim to web/tutorial.md."
echo "Run the Windows package workflow manually with publish_release=true to create the public ZIP release."
