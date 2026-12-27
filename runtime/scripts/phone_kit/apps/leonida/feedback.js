// Loaded after Phone Kit and the list handler. Both process input synchronously.
(() => {
  const webview = window.chrome?.webview;
  const view = document.getElementById('view');
  if (!webview || !window.phone?.emit || !view) return;

  function snapshot() {
    const focus = view.querySelector('.pk-focus');
    const field = view.querySelector('.field:not([hidden])');
    return {
      focus, field,
      length: field?.value.length,
      editing: field?.dataset.pkEditing === '1',
      option: focus?.selectedIndex,
      row: view.querySelector('.viewport')?.getAttribute('aria-activedescendant'),
      screen: view.firstElementChild,
      back: focus?.classList.contains('back')
    };
  }

  function classify(key, before, after) {
    if (before.screen !== after.screen) {
      if (key === 'b' || before.back) return 'back';
      if (key === 'a') return 'open';
      return;
    }
    if (before.field && before.field === after.field && before.length !== after.length)
      return before.length > after.length ? 'erase' : 'type';
    if (before.editing !== after.editing || before.field !== after.field)
      return after.editing || (after.field && !before.field) ? 'edit' : 'back';
    if (before.focus !== after.focus || before.option !== after.option || before.row !== after.row)
      return 'move';
  }

  // Refresh the baseline after automatic focus restoration, profile changes
  // and asynchronous renders. Only actual input messages can emit a sound.
  let before = snapshot();
  const reset = () => { before = snapshot(); };
  // WebView2 can run mutation observers between the SDK listener and ours.
  // Defer baseline changes until the whole input message has been handled.
  let scheduled=false;
  new MutationObserver(() => {
    if (scheduled) return;
    scheduled=true;
    setTimeout(()=>{scheduled=false;reset();},0);
  }).observe(view, {
    subtree:true, childList:true, attributes:true,
    attributeFilter:['class','hidden','aria-activedescendant','data-pk-editing']
  });
  document.addEventListener('DOMContentLoaded', reset);
  // A pointer click can render a new page before the next controller event.
  // SDK presses use synthetic clicks, whose baseline must survive until classify.
  document.addEventListener('click', event => { if (event.isTrusted) reset(); });
  phone.on('open', reset);
  webview.addEventListener('message', ({data}) => {
    if (data?.t !== 'pad' && data?.t !== 'key') return;
    const key = data.t === 'pad' ? data.b : ({13:'a',8:'b',27:'b'})[data.vk];
    const after = snapshot();
    const action = classify(key, before, after);
    before = after;
    if (action && !document.hidden) phone.emit('fruit.ui.feedback', action);
  });
})();
