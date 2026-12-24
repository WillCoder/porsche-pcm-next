export const VIN_DOMAIN = 'PCMNEXT-VIN-V1:';
export const LICENSE_ENDPOINT = globalThis.PCMNEXT_LICENSE_ENDPOINT || '';
export const GITHUB_ISSUE_BASE =
  'https://github.com/WillCoder/porsche-pcm-next/issues/new?template=beta-license-request.yml';

const TRANSLIT = {
  A: 1, B: 2, C: 3, D: 4, E: 5, F: 6, G: 7, H: 8,
  J: 1, K: 2, L: 3, M: 4, N: 5, P: 7, R: 9,
  S: 2, T: 3, U: 4, V: 5, W: 6, X: 7, Y: 8, Z: 9,
};
const WEIGHTS = [8, 7, 6, 5, 4, 3, 2, 10, 0, 9, 8, 7, 6, 5, 4, 3, 2];

export function iso3779CheckDigit(vin17) {
  let total = 0;
  for (let i = 0; i < 17; i++) {
    const ch = vin17[i];
    const v = ch >= '0' && ch <= '9' ? Number(ch) : TRANSLIT[ch];
    total += v * WEIGHTS[i];
  }
  const rem = total % 11;
  return rem === 10 ? 'X' : String(rem);
}

export function validateVin(raw) {
  if (typeof raw !== 'string') return { ok: false, error: 'VIN 必须为文本 / VIN must be text' };
  const norm = raw.trim().toUpperCase();
  if (norm.length !== 17) return { ok: false, error: 'VIN 必须为 17 位 / VIN must be 17 characters' };
  if (!/^[0-9A-HJ-NPR-Z]{17}$/.test(norm)) {
    return { ok: false, error: '包含非法字符 (I/O/Q 禁用) / Invalid characters (no I/O/Q)' };
  }
  if (!norm.startsWith('WP0') && !norm.startsWith('WP1')) {
    return { ok: false, error: '仅支持保时捷 WP0 / WP1 / Porsche WP0 or WP1 required' };
  }
  // RoW / EU / CHN Porsche VINs use ZZZ filler in VDS or Z in position 9; NA VINs use ISO 3779 check digit.
  if (norm.slice(3, 6) !== 'ZZZ' && norm[8] !== 'Z') {
    const exp = iso3779CheckDigit(norm);
    if (norm[8] !== exp) {
      return { ok: false, error: `北美 VIN 校验位不匹配 (应为 ${exp}) / Check digit mismatch (${exp})` };
    }
  }
  return { ok: true, vin: norm };
}

export function bytesToHex(bytes) {
  return Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
}

export async function computeVinHashHex(vin) {
  const checked = validateVin(vin);
  if (!checked.ok) throw new Error(checked.error);
  const data = new TextEncoder().encode(VIN_DOMAIN + checked.vin);
  const digest = await globalThis.crypto.subtle.digest('SHA-256', data);
  return bytesToHex(new Uint8Array(digest));
}

export function buildIssueUrl(vinHashHex) {
  if (!/^[0-9a-f]{64}$/.test(vinHashHex)) return GITHUB_ISSUE_BASE;
  return `${GITHUB_ISSUE_BASE}&vin_hash=${encodeURIComponent(vinHashHex)}`;
}

if (typeof document !== 'undefined') {
  const form = document.getElementById('lic-form');
  const input = document.getElementById('vin-input');
  const preview = document.getElementById('hash-preview');
  const copyBtn = document.getElementById('copy-btn');
  const ghBtn = document.getElementById('github-req-btn');
  const betaActions = document.getElementById('beta-actions');
  const directActions = document.getElementById('direct-actions');
  const submitBtn = document.getElementById('submit-btn');
  const statusEl = document.getElementById('status');
  const directMode = Boolean(LICENSE_ENDPOINT);
  let currentHash = '';

  if (directMode) {
    betaActions.style.display = 'none';
    directActions.style.display = 'flex';
  }

  const setStatus = (msg, kind = '') => {
    statusEl.textContent = msg;
    statusEl.className = `status ${kind}`.trim();
  };

  const resetOutputs = () => {
    currentHash = '';
    preview.textContent = 'VIN Hash (SHA-256): —';
    if (copyBtn) copyBtn.disabled = true;
    if (ghBtn) {
      ghBtn.classList.add('disabled');
      ghBtn.href = GITHUB_ISSUE_BASE;
    }
    if (submitBtn) submitBtn.disabled = true;
  };

  input.addEventListener('input', async () => {
    const val = input.value.trim().toUpperCase();
    resetOutputs();
    setStatus('');
    if (val.length < 17) return;

    const checked = validateVin(val);
    if (!checked.ok) {
      setStatus(checked.error, 'err');
      return;
    }
    try {
      currentHash = await computeVinHashHex(checked.vin);
      preview.textContent = `VIN Hash (SHA-256): ${currentHash}`;
      if (copyBtn) copyBtn.disabled = false;
      if (ghBtn) {
        ghBtn.classList.remove('disabled');
        ghBtn.href = buildIssueUrl(currentHash);
      }
      if (submitBtn) submitBtn.disabled = false;
      setStatus('校验通过，已在本地生成 SHA-256 哈希 / Valid VIN; hash computed locally.', 'ok');
    } catch (err) {
      setStatus(err.message || String(err), 'err');
    }
  });

  if (copyBtn) {
    copyBtn.addEventListener('click', async () => {
      if (!currentHash) return;
      try {
        await navigator.clipboard.writeText(currentHash);
        setStatus('已复制 64 位 VIN 哈希 / Copied 64-char vin_hash.', 'ok');
      } catch {
        setStatus('请手动选中并复制上方哈希 / Please copy the hash above manually.', 'err');
      }
    });
  }

  form.addEventListener('submit', async (ev) => {
    ev.preventDefault();
    if (!directMode || !currentHash) return;
    submitBtn.disabled = true;
    setStatus('正在签发 / Signing...');
    try {
      const turnstileToken = globalThis.turnstile ? globalThis.turnstile.getResponse() : '';
      const resp = await fetch(LICENSE_ENDPOINT, {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ vin_hash: currentHash, turnstile_token: turnstileToken }),
      });
      if (!resp.ok) {
        const text = await resp.text();
        throw new Error(text || `HTTP ${resp.status}`);
      }
      const wire = new Uint8Array(await resp.arrayBuffer());
      if (wire.length !== 224) {
        throw new Error(`返回长度异常 (${wire.length} B，应为 224 B)`);
      }
      const blob = new Blob([wire], { type: 'application/octet-stream' });
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = 'license.pfr';
      document.body.appendChild(a);
      a.click();
      a.remove();
      URL.revokeObjectURL(url);
      setStatus('已下载 license.pfr (224 B) / Downloaded license.pfr', 'ok');
    } catch (err) {
      setStatus(err.message || String(err), 'err');
    } finally {
      submitBtn.disabled = !currentHash;
    }
  });
}
