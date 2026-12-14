(() => {
  const el = id => document.getElementById(id);
  const query = el("query"), filter = el("filter"), stars = el("stars"), note = el("note");
  const books = [["The Salt Road", "essay", true], ["A River After Rain", "poem", true], ["Field Guide to Silence", "essay", false]];
  let changed = 0;
  function update(){
    const term = query.value.toLowerCase().trim();
    let matches = 0;
    books.forEach(([name, format, favorite], i) => {
      const hit = name.toLowerCase().includes(term) && (filter.value === "all" || format === filter.value) && (!stars.checked || favorite);
      el("book" + i).className = hit ? "row" : "hidden";
      if(hit) matches++;
    });
    el("count").textContent = matches + (matches === 1 ? " title" : " titles");
    el("empty").className = matches ? "hidden" : "row";
    document.title = "Reading room · " + matches;
  }
  query.addEventListener("input", update);
  filter.onchange = update;
  stars.onchange = update;
  note.oninput = () => { el("state").textContent = note.value.length + " characters"; };
  el("save").onclick = () => { el("state").textContent = note.value ? "Pinned: " + note.value : "Nothing pinned"; };
  document.addEventListener("change", event => {
    el("activity").textContent = ++changed + " changes · " + event.target.id;
  });
  update();
})();
