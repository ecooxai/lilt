'use strict';
if (!window.catalog || window.catalog.source !== '/model.js' ||
    document.currentScript.getAttribute('src') !== '/view.js') {
    throw new Error('Script order');
}
document.getElementById('name').textContent = window.catalog.title;
document.getElementById('shell').className = 'ready';
