import type { FeedPage } from '@pixovue/contracts';

export const PANEL_WIDTH = 52;
export const PANEL_HEIGHT = 16;
export const PANEL_BACKGROUND = '#101419';

type Glyph = { width: number; rows: string[] };

const patterns: Record<string, string> = {
  A: '010101111101101',
  B: '110101110101110',
  C: '011100100100011',
  D: '110101101101110',
  E: '111100110100111',
  F: '111100110100100',
  G: '011100101101011',
  H: '101101111101101',
  I: '111010010010111',
  J: '001001001101010',
  K: '101101110101101',
  L: '100100100100111',
  M: '101111111101101',
  N: '101111111111101',
  O: '010101101101010',
  P: '110101110100100',
  Q: '010101101111011',
  R: '110101110101101',
  S: '011100010001110',
  T: '111010010010010',
  U: '101101101101111',
  V: '101101101101010',
  W: '101101111111101',
  X: '101101010101101',
  Y: '101101010010010',
  Z: '111001010100111',
  '0': '111101101101111',
  '1': '010110010010111',
  '2': '110001010100111',
  '3': '110001010001110',
  '4': '101101111001001',
  '5': '111100110001110',
  '6': '011100111101111',
  '7': '111001010010010',
  '8': '111101111101111',
  '9': '111101111001110',
  '.': '000000000000010',
  '-': '000000111000000',
  '+': '000010111010000',
  ':': '000010000010000',
  '/': '001001010100100',
  '%': '101001010100101',
  $: '010111110011010',
  '!': '010010010000010',
  '~': '000000011110000',
  '?': '110001010000010',
  '&': '010101010101011',
  ' ': '000000000000000',
};

function glyph(char: string): Glyph {
  const pattern = patterns[char] ?? patterns['?'];
  const rows = Array.from({ length: 5 }, (_, y) =>
    pattern.slice(y * 3, y * 3 + 3),
  );
  if (char === ' ') return { width: 2, rows: rows.map(() => '00') };
  if (char === '.' || char === ':' || char === '!')
    return { width: 1, rows: rows.map((row) => row[1]) };
  return { width: 3, rows };
}

function textWidth(text: string, sx: number, gap: number): number {
  const chars = [...text];
  if (chars.length === 0) return 0;
  return (
    chars.reduce((sum, char) => sum + glyph(char).width * sx, 0) +
    (chars.length - 1) * gap
  );
}

function drawText(
  grid: string[],
  text: string,
  x: number,
  y: number,
  sx: number,
  sy: number,
  color: string,
  gap = 1,
) {
  let cursor = x;
  for (const char of [...text]) {
    const g = glyph(char);
    for (let row = 0; row < 5; row++) {
      for (let col = 0; col < g.width; col++) {
        if (g.rows[row][col] !== '1') continue;
        for (let dy = 0; dy < sy; dy++) {
          for (let dx = 0; dx < sx; dx++) {
            const px = cursor + col * sx + dx;
            const py = y + row * sy + dy;
            if (px >= 0 && px < PANEL_WIDTH && py >= 0 && py < PANEL_HEIGHT)
              grid[py * PANEL_WIDTH + px] = color;
          }
        }
      }
    }
    cursor += g.width * sx + gap;
  }
}

function splitLabel(
  label: string,
  maxWidth: number,
): [string, string] | undefined {
  let best: [string, string] | undefined;
  let bestScore = Number.POSITIVE_INFINITY;
  let bestWordBoundary = false;
  for (let i = 1; i < label.length; i++) {
    const wordBoundary = label[i] === ' ' || label[i - 1] === ' ';
    const left = label.slice(0, i).trimEnd();
    const right = label.slice(i).trimStart();
    if (!left || !right) continue;
    const leftWidth = textWidth(left, 1, 1);
    const rightWidth = textWidth(right, 1, 1);
    if (leftWidth > maxWidth || rightWidth > maxWidth) continue;
    const score = Math.abs(leftWidth - rightWidth);
    if (
      (wordBoundary && !bestWordBoundary) ||
      (wordBoundary === bestWordBoundary && score < bestScore)
    ) {
      best = [left, right];
      bestScore = score;
      bestWordBoundary = wordBoundary;
    }
  }
  return best;
}

/** Rasterize the same compact bitmap layout used by the TC002 Berry app. */
export function renderPanelRaster(page?: FeedPage): string[] {
  const grid = Array.from(
    { length: PANEL_WIDTH * PANEL_HEIGHT },
    () => PANEL_BACKGROUND,
  );
  let label = (page?.label ?? 'PIXOVUE').toUpperCase();
  if (page?.quality === 'stale') label = '!' + label;
  else if (page?.quality === 'delayed') label = 'D ' + label;
  else if (page?.quality === 'closed') label = 'CL ' + label;
  const unavailable = page?.quality === 'unavailable';
  const value = (
    unavailable ? '--' : (page?.estimate ? '~' : '') + (page?.value ?? '--')
  ).toUpperCase();
  const labelColor = '#AAB6C5';
  const valueColor =
    page?.quality === 'stale' || unavailable
      ? '#777777'
      : (page?.color ?? '#777777');

  // Single-row labels share a horizontal line with the value when both fit.
  for (const valueSx of [3, 2, 1]) {
    const valueSy = valueSx >= 2 ? 3 : 2;
    const valueWidth = textWidth(value, valueSx, 1);
    for (const labelSx of [2, 1]) {
      const labelSy = 2;
      const labelWidth = textWidth(label, labelSx, 1);
      if (labelWidth > 48 - valueWidth) continue;
      drawText(
        grid,
        label,
        1,
        Math.floor((PANEL_HEIGHT - 5 * labelSy) / 2),
        labelSx,
        labelSy,
        labelColor,
      );
      drawText(
        grid,
        value,
        51 - valueWidth,
        Math.floor((PANEL_HEIGHT - 5 * valueSy) / 2),
        valueSx,
        valueSy,
        valueColor,
      );
      return grid;
    }
    // Two-line labels occupy the left column beside a larger value.
    const lines = splitLabel(label, 48 - valueWidth);
    if (!lines) continue;
    const [first, second] = lines;
    drawText(grid, first, 1, 2, 1, 1, labelColor);
    drawText(grid, second, 1, 8, 1, 1, labelColor);
    drawText(
      grid,
      value,
      51 - valueWidth,
      Math.floor((PANEL_HEIGHT - 5 * valueSy) / 2),
      valueSx,
      valueSy,
      valueColor,
    );
    return grid;
  }

  // Last resort: one complete label row and a complete value row.
  const labelGap = textWidth(label, 1, 1) <= PANEL_WIDTH ? 1 : 0;
  drawText(
    grid,
    label,
    Math.max(0, Math.floor((PANEL_WIDTH - textWidth(label, 1, labelGap)) / 2)),
    0,
    1,
    1,
    labelColor,
    labelGap,
  );
  let valueSx = textWidth(value, 2, 1) <= 50 ? 2 : 1;
  let valueGap = textWidth(value, valueSx, 1) <= PANEL_WIDTH ? 1 : 0;
  let valueWidth = textWidth(value, valueSx, valueGap);
  if (valueWidth > PANEL_WIDTH) {
    valueSx = 1;
    valueGap = 0;
    valueWidth = textWidth(value, 1, 0);
  }
  drawText(
    grid,
    value,
    Math.max(0, Math.floor((PANEL_WIDTH - valueWidth) / 2)),
    6,
    valueSx,
    2,
    valueColor,
    valueGap,
  );
  return grid;
}
