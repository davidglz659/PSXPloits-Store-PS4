(() => {
  'use strict';
  const root = document.getElementById('psxp-covers');
  if (!root) return;
  const rows = Array.from(root.querySelectorAll('tr[data-cover-id]'));
  const $ = id => document.getElementById(id);
  const start = $('psxp-cover-start'), stop = $('psxp-cover-stop'), restore = $('psxp-cover-restore');
  const manual = $('psxp-manual-start'), auth = $('psxp-cover-authorized');
  const summary = $('psxp-cover-summary'), bar = $('psxp-cover-progress');
  let running = false, cancel = false;
  function setRunning(value) {
    running = value; start.disabled = value; manual.disabled = value; restore.disabled = value;
    stop.disabled = !value;
    if (!value) {
      start.textContent = 'Generar carátulas pendientes (' + rows.filter(row => row.dataset.ready !== '1').length + ')';
    }
  }
  async function send(action, row, icon) {
    const fd = new FormData();
    fd.set('action', action); fd.set('nonce', root.dataset.nonce);
    fd.set('authorized', auth.checked ? 'yes' : '');
    if (row) fd.set('id', row.dataset.coverId);
    if (icon) fd.set('icon', icon);
    const res = await fetch(root.dataset.endpoint, {method: 'POST', credentials: 'same-origin', body: fd});
    let json;
    try { json = await res.json(); } catch (_) { throw Error('Respuesta inesperada del servidor (HTTP ' + res.status + ').'); }
    if (!json.success) throw Error(json.data && json.data.message || 'No se pudo generar la carátula.');
    return json.data;
  }
  function status(row, text) { row.querySelector('.psxp-cover-status').textContent = text; }
  async function make(row, icon) {
    status(row, 'Leyendo icono y generando…');
    try {
      const result = await send('psxp_generate_cover', row, icon);
      const url = new URL(result.url, window.location.href);
      if (url.protocol !== 'https:') throw Error('La URL de la carátula no es HTTPS.');
      const a = document.createElement('a');
      a.href = url.href; a.target = '_blank'; a.rel = 'noopener';
      const img = document.createElement('img'); img.src = url.href; img.alt = row.cells[0].textContent;
      img.width = 128; img.height = 72; img.loading = 'lazy'; a.append(img);
      row.querySelector('.psxp-cover-preview').replaceChildren(a);
      row.dataset.ready = '1';
      status(row, 'Generada');
      return true;
    } catch (e) {
      status(row, 'No generada: ' + e.message);
      return false;
    }
  }
  start.addEventListener('click', async () => {
    if (running) return;
    if (!auth.checked) { summary.textContent = 'Confirma primero el permiso para utilizar los iconos.'; return; }
    const pending = rows.filter(row => row.dataset.ready !== '1');
    if (!pending.length) { summary.textContent = 'Todas las carátulas están generadas.'; return; }
    cancel = false; setRunning(true); bar.max = pending.length; bar.value = 0;
    let done = 0, success = 0;
    for (const row of pending) {
      if (cancel) break;
      summary.textContent = (done + 1) + '/' + pending.length + ': ' + row.cells[0].textContent;
      if (await make(row)) success += 1;
      done += 1; bar.value = done;
    }
    summary.textContent = (cancel ? 'Detenido. ' : 'Finalizado. ') + success + ' generadas; ' + (done - success) + ' con error; ' + (pending.length - done) + ' pendientes. Abre el detalle para verlas.';
    setRunning(false);
  });
  stop.addEventListener('click', () => { cancel = true; stop.disabled = true; summary.textContent = 'Deteniendo después de la imagen actual…'; });
  manual.addEventListener('click', async () => {
    if (running) return;
    if (!auth.checked) { summary.textContent = 'Confirma primero el permiso para utilizar el icono.'; return; }
    const row = rows.find(row => row.dataset.coverId === $('psxp-manual-app').value);
    const icon = $('psxp-manual-icon').files[0];
    if (!row || !icon) { summary.textContent = 'Selecciona la ficha y su icono PNG.'; return; }
    setRunning(true); stop.disabled = true;
    summary.textContent = (await make(row, icon)) ? 'Carátula manual generada.' : 'No se pudo generar. Consulta el detalle de la ficha.';
    setRunning(false);
  });
  restore.addEventListener('click', async () => {
    if (running || !window.confirm('¿Restaurar las carátulas anteriores? Las fichas y los demás datos no cambiarán.')) return;
    setRunning(true); stop.disabled = true;
    try {
      const result = await send('psxp_restore_covers');
      summary.textContent = result.message;
      window.location.reload();
    } catch (e) { summary.textContent = e.message; setRunning(false); }
  });
})();
