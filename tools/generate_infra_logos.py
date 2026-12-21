#!/usr/bin/env python3
"""Generate 64px transparent PNGs from pinned Simple Icons 16.41.0.

Pass the extracted npm package directory and the installed @resvg/resvg-js
directory. No live Logo.dev request is needed to regenerate this fallback.
"""
import argparse
import json
from pathlib import Path
import subprocess

BRANDS={
    'github':'github','cloudflare':'cloudflare','cf-workers':'cloudflareworkers',
    'gcp':'googlecloud','vercel':'vercel','upstash':'upstash','anthropic':'anthropic',
    'docker':'docker','npm':'npm','pypi':'pypi','sentry':'sentry','resend':'resend',
    'posthog':'posthog','openrouter':'openrouter','deepseek':'deepseek','kimi':'kimi',
    'fly':'flydotio',
}


def generate(package:Path,rasterizer:Path,output:Path):
    metadata={x['slug']:x for x in json.loads((package/'data/simple-icons.json').read_text())}
    version=json.loads((package/'package.json').read_text())['version']
    if version!='16.41.0':
        raise ValueError('expected the pinned 16.41.0 package')
    rows=[]
    for service,slug in BRANDS.items():
        item=metadata[slug]
        color=item['hex']
        source=(package/'icons'/f'{slug}.svg').read_text()
        svg=source.replace('<path ',f'<path fill="#{color}" ',1)
        # Resvg rasterizes the unchanged official path. The viewBox's aspect
        # ratio remains intact and a transparent margin improves readability.
        # Render at exact 64px (firmware validates dimensions for network PNGs).
        script="""const {Resvg}=require(process.argv[1]);const fs=require('fs');
const s=fs.readFileSync(0,'utf8'); const wrapped='<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="-3 -3 30 30">'+s.replace(/^.*?<svg[^>]*>/s,'').replace(/<\\/svg>\\s*$/,'')+'</svg>';
process.stdout.write(new Resvg(wrapped).render().asPng());"""
        png=subprocess.run(['node','-e',script,str(rasterizer.resolve())],input=svg.encode(),capture_output=True,check=True).stdout
        rows.append((service,color,png))
    with output.open('w') as f:
        f.write('// Simple Icons 16.41.0, CC0 1.0; brand names and marks retain their respective rights.\n#pragma once\n#include <cstddef>\n#include <cstdint>\n#include <cstring>\nnamespace pixovue::infra::logos {\nstruct Logo {const char* id;const char* hex;const uint8_t* png;size_t size;};\n')
        for i,(sid,color,png) in enumerate(rows):
            f.write(f'inline constexpr uint8_t kLogo{i}[]={{'+','.join(map(str,png))+'};\n')
        f.write('inline constexpr Logo kLogos[]={\n')
        for i,(sid,color,png) in enumerate(rows):
            f.write(f'  {{"{sid}","{color}",kLogo{i},sizeof(kLogo{i})}},\n')
        f.write('};\ninline const Logo* find(const char* id){if(!id)return nullptr;for(const auto& x:kLogos)if(!std::strcmp(id,x.id))return &x;return nullptr;}\n}\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package',type=Path)
    parser.add_argument('rasterizer',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    generate(args.package,args.rasterizer,args.output)
