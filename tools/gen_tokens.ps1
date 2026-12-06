# Copyright (c) 2026 cahyata
# SPDX-License-Identifier: MIT

# Generates ui/tokens.css and src/tokens.h from design/tokens.json.
# Usage: powershell -ExecutionPolicy Bypass -File tools\gen_tokens.ps1
# build.ps1 runs this first, so ui/tokens.css and src/tokens.h are always in step with design/tokens.json.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$t = Get-Content (Join-Path $root 'design\tokens.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$nl = "`n"
$o = New-Object System.Text.StringBuilder
[void]$o.Append("/* NeonNet design tokens. Generated from design/tokens.json by tools/gen_tokens.ps1. Do not edit by hand. */$nl")

$themes = @($t.color.themes)
for ($i = 0; $i -lt $themes.Count; $i++) {
    $id = $themes[$i].id
    # NeonNet marks the page with html.light / html.hc; [data-theme] is for the catalog and other projects.
    $app = switch ($id) { 'light' { 'html.light' } 'contrast-dark' { 'html.hc:not(.light)' } 'contrast-light' { 'html.hc.light' } default { $null } }
    $sel = if ($i -eq 0) { ":root,[data-theme=`"$id`"]" } elseif ($app) { "$app,[data-theme=`"$id`"]" } else { "[data-theme=`"$id`"]" }
    [void]$o.Append("$sel{")
    if ($id -like '*light') { [void]$o.Append("color-scheme:light;") } else { [void]$o.Append("color-scheme:dark;") }
    foreach ($c in $t.color.tokens) {
        $v = $c.value.PSObject.Properties[$id]
        if ($null -eq $v) { $v = $c.value.PSObject.Properties[$themes[0].id] }
        [void]$o.Append("--$($c.name):$($v.Value);")
    }
    [void]$o.Append("}$nl")
}

[void]$o.Append(":root{")
foreach ($f in @($t.spacing.tokens + $t.radius.tokens + $t.cut.tokens + $t.zIndex.tokens)) { [void]$o.Append("--$($f.name):$($f.value);") }
foreach ($p in $t.type.families.PSObject.Properties) { [void]$o.Append("--font-$($p.Name):$($p.Value);") }
[void]$o.Append("}$nl")

# An incognito window swaps the primary accent for green.
[void]$o.Append(":root.incog{--accent-primary:#35ffa0;--accent-primary-soft:#9dffd0}$nl")

$out = Join-Path $root 'ui\tokens.css'
[System.IO.File]::WriteAllText($out, $o.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Host "wrote ui\tokens.css ($($t.color.tokens.Count) colours)"

# The same colours for the code that paints the window itself (menus, dialogs, tab strip).
# Only plain #rrggbb tokens; the ones with an alpha (border, shadow, scanline) stay CSS-only.
# Values are COLORREF (0x00BBGGRR), one table per theme in the order of color.themes.
$h = New-Object System.Text.StringBuilder
[void]$h.Append("// NeonNet design tokens for native painting. Generated from design/tokens.json by tools/gen_tokens.ps1. Do not edit by hand.$nl#pragma once${nl}${nl}namespace tok {$nl")
$hex = @($t.color.tokens | Where-Object { $_.value.PSObject.Properties[$themes[0].id].Value -match '^#[0-9a-fA-F]{6}$' })
function Id($n) { $n -replace '-', '_' }
[void]$h.Append("struct Palette {")
foreach ($c in $hex) { [void]$h.Append(" unsigned long $(Id $c.name);") }
[void]$h.Append(" };$nl")
[void]$h.Append("enum Theme { Dark, Light, ContrastDark, ContrastLight };$nl")
[void]$h.Append("static const Palette kPalette[] = {$nl")
foreach ($th in $themes) {
    [void]$h.Append("    {")
    $vals = foreach ($c in $hex) {
        $v = $c.value.PSObject.Properties[$th.id]
        if ($null -eq $v) { $v = $c.value.PSObject.Properties[$themes[0].id] }
        $r = $v.Value.Substring(1, 2); $g = $v.Value.Substring(3, 2); $b = $v.Value.Substring(5, 2)
        " 0x$($b.ToUpper())$($g.ToUpper())$($r.ToUpper())"
    }
    [void]$h.Append(($vals -join ',') + " },$nl")
}
[void]$h.Append("};$nl} // namespace tok$nl")
$hout = Join-Path $root 'src/tokens.h'
[System.IO.File]::WriteAllText($hout, $h.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Host "wrote src/tokens.h ($($hex.Count) colours)"
