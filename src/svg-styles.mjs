// SPDX-License-Identifier: Apache-2.0
// Resolve Mermaid's browser CSS to SVG presentation attributes for Batik.
import { writeFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
import { dirname, join, parse } from 'node:path';
import { pathToFileURL } from 'node:url';

const [cli, ...inputs] = process.argv.slice(2);
const require = createRequire(pathToFileURL(cli));
const puppeteer = require('puppeteer');
const browser = await puppeteer.launch({headless: true});

try {
    const page = await browser.newPage();
    await page.setRequestInterception(true);
    let current;
    page.on('request', request => {
        if (request.url() === current || request.url().startsWith('data:')) {
            return request.continue();
        }
        return request.abort();
    });

    for (const input of inputs) {
        current = pathToFileURL(input).href;
        await page.goto(current);
        const svg = await page.evaluate(() => {
            const root = document.documentElement;
            if (!(root instanceof SVGSVGElement)) {
                throw new Error('Mermaid output is not an SVG document');
            }
            const properties = [
                'alignment-baseline', 'clip-path', 'color', 'display',
                'dominant-baseline', 'fill', 'fill-opacity', 'fill-rule', 'filter',
                'font-family', 'font-size', 'font-style', 'font-weight',
                'letter-spacing', 'marker-end', 'marker-mid', 'marker-start',
                'mask', 'opacity', 'paint-order', 'stroke', 'stroke-dasharray',
                'stroke-dashoffset', 'stroke-linecap', 'stroke-linejoin',
                'stroke-opacity', 'stroke-width', 'text-anchor', 'text-decoration',
                'visibility'
            ];
            const elements = [root, ...root.querySelectorAll('*')].filter(element =>
                element instanceof SVGElement && element.localName !== 'style'
            );
            // Snapshot first so replacing inherited styles cannot affect later reads.
            const styles = elements.map(element => {
                const computed = getComputedStyle(element);
                return properties.map(property => {
                    const value = computed.getPropertyValue(property);
                    return value.replace(/url\(["']?[^"')]*#([^"')]+)["']?\)/g, 'url(#$1)');
                });
            });
            const textDefaults = {
                filter: 'none',
                'marker-start': 'none',
                'marker-mid': 'none',
                'marker-end': 'none',
                opacity: '1',
                visibility: 'visible'
            };
            root.querySelectorAll('style').forEach(style => style.remove());
            elements.forEach((element, index) => {
                element.removeAttribute('style');
                properties.forEach((property, p) => {
                    const value = styles[index][p];
                    // Explicit defaults on text runs can hide glyphs in Batik.
                    if ((element.localName === 'text' || element.localName === 'tspan')
                        && Object.hasOwn(textDefaults, property) && value === textDefaults[property]) {
                        element.removeAttribute(property);
                        return;
                    }
                    if (value !== '') element.setAttribute(property, value);
                });
            });
            return new XMLSerializer().serializeToString(root);
        });
        await writeFile(join(dirname(input), parse(input).name + '.styles.xml'), svg);
    }
} finally {
    await browser.close();
}
