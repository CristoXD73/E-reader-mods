// Apps to start from. Every one is made only of the blocks people have themselves.
let lastId = 0;
const newId = () => "b" + Date.now().toString(36) + (++lastId).toString(36);
const inDays = n => { const d = new Date(); d.setDate(d.getDate() + n); return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`; };
const FILL = { id: "fill", t: "space", size: "fill" }, FILL2 = { id: "fill2", t: "space", size: "fill" };

const TEMPLATES = [
  { name: "Water", group: "Every day", asks: [["w", "name", "What do you want to count?"], ["w", "goal", "How many a day?"], ["w", "icon", "Which drawing do you want to tap?"]], icon: "drop", about: "Tap a drop for every glass", pages: [{ id: "p1", name: "Today", blocks: [
    { id: "a", t: "date" }, { id: "b", t: "line" }, { id: "c", t: "space", size: "m" },
    { id: "w", t: "counter", name: "Glasses", goal: 8, step: 1, show: "icons", icon: "drop", again: "day" }, FILL,
    { id: "g", t: "bar", of: "w" },
    { id: "h", t: "text", text: "{Glasses} so far today", size: "m", align: "center" }] }] },

  { name: "Dinner", group: "Home", asks: [["d", "list", "What do you like to eat?"]], icon: "cooking-pot", about: "Decides what you eat tonight", pages: [{ id: "p1", name: "Dinner", blocks: [
    { id: "a", t: "space", size: "m" }, { id: "b", t: "picture", icon: "cooking-pot", size: "m" },
    { id: "c", t: "title", text: "What's for dinner?", size: "l", align: "center" },
    { id: "d", t: "pick", list: "Pasta with lemon\nTomato soup and toast\nFried rice\nTacos\nBaked potatoes\nPizza\nOmelette and salad\nLeftovers", wait: "Tap to find out", size: "m" }, FILL,
    { id: "g", t: "button", text: "Something else", icon: "dice-five", does: [{ do: "roll", to: "d" }] }] }] },

  { name: "Packing", group: "Home", asks: [["a", "text", "What is the list for?"], ["b", "list", "What goes on it?"]], icon: "suitcase", about: "Tick it off, start again next trip", pages: [{ id: "p1", name: "Bag", blocks: [
    { id: "a", t: "title", text: "Packing", rule: true },
    { id: "b", t: "checklist", list: "Passport\nCharger\nToothbrush\nSocks\nHeadphones\nA good book\nXteink\nKeys", again: "never" }, FILL,
    { id: "c", t: "button", text: "Start again", look: "line", does: [{ do: "clear", to: "b" }] }] }] },

  { name: "Flashcards", group: "Learn", asks: [["a", "text", "What do you want to learn?"], ["b", "list", "Write your cards"]], icon: "translate", about: "Learn words, one card at a time", pages: [{ id: "p1", name: "Cards", blocks: [
    { id: "a", t: "title", text: "German", size: "l", rule: true }, { id: "f", t: "space", size: "s" },
    { id: "b", t: "cards", list: "der Buchladen = the bookshop\ndie Seite = the page\nlesen = to read\ndas Kapitel = the chapter\ndie Geschichte = the story\nleise = quiet", size: "l" }] }] },

  { name: "Score", group: "Play", asks: [["b", "name", "Who is the first player?"], ["c", "name", "And the second?"]], icon: "trophy", about: "Two players, no paper", pages: [{ id: "p1", name: "Score", blocks: [
    { id: "a", t: "title", text: "Score", rule: true }, { id: "s1", t: "space", size: "l" },
    { id: "b", t: "counter", name: "Anna", step: 1, wide: "half", show: "number", again: "never" },
    { id: "c", t: "counter", name: "Ben", step: 1, wide: "half", show: "number", again: "never" }, FILL,
    { id: "d", t: "button", text: "New game", look: "line", does: [{ do: "set", n: 0, to: "b" }, { do: "set", n: 0, to: "c" }] }] }] },

  { name: "Countdown", group: "Every day", asks: [["b", "name", "What are you looking forward to?"], ["b", "date", "When is it?"], ["a", "icon", "Which drawing fits?"]], icon: "airplane", about: "Days until something good", pages: [{ id: "p1", name: "Countdown", blocks: [
    FILL, { id: "a", t: "picture", icon: "airplane", size: "l" }, { id: "b", t: "countdown", name: "Lisbon", date: inDays(42) }, FILL2] }] },

  { name: "Pancakes", group: "Home", asks: [["a", "text", "What are you cooking?"], ["c", "list", "What do you need?"], ["g", "text", "What do you do first?"], ["l", "text", "And then?"]], icon: "fork-knife", about: "A recipe with a page for every step", pages: [
    { id: "p1", name: "Shopping", blocks: [
      { id: "a", t: "title", text: "Pancakes", rule: true }, { id: "b", t: "text", text: "For four people, 25 minutes" },
      { id: "c", t: "checklist", list: "250 g flour\n3 eggs\n500 ml milk\nA pinch of salt\nButter for the pan", again: "day" }, FILL,
      { id: "d", t: "button", text: "Start cooking", does: [{ do: "page", to: "p2" }] }] },
    { id: "p2", name: "Mix", blocks: [
      { id: "e", t: "title", text: "Mix", rule: true },
      { id: "g", t: "text", text: "Whisk flour, eggs, milk and salt until there are no lumps. Let it rest for ten minutes.", size: "l" }, { ...FILL, id: "h" },
      { id: "i", t: "button", text: "Back", look: "line", wide: "half", does: [{ do: "page", to: "p1" }] },
      { id: "j", t: "button", text: "Next", wide: "half", does: [{ do: "page", to: "p3" }] }] },
    { id: "p3", name: "Bake", blocks: [
      { id: "k", t: "title", text: "Bake", rule: true },
      { id: "l", t: "text", text: "Melt a little butter. Bake each one for two minutes, turn it, one more minute.", size: "l" },
      { id: "n", t: "counter", name: "Pancakes done", step: 1, show: "number", again: "day" }, { ...FILL, id: "m" },
      { id: "o", t: "button", text: "Back", look: "line", wide: "half", does: [{ do: "page", to: "p2" }] },
      { id: "q", t: "button", text: "Done", wide: "half", does: [{ do: "page", to: "p1" }] }] }] },

  { name: "Story", group: "Play", asks: [["a", "text", "What is your story called?"], ["b", "text", "How does it begin?"], ["c", "text", "What can the reader choose?"], ["d", "text", "Or what else?"]], icon: "compass", about: "The reader decides what happens", pages: [
    { id: "p1", name: "The door", blocks: [
      { id: "a", t: "title", text: "The Lighthouse", rule: true },
      { id: "b", t: "text", text: "The lamp went out an hour ago. You stand at the foot of the stairs with a wet coat and one match left.", size: "l" }, FILL,
      { id: "c", t: "button", text: "Climb the stairs", does: [{ do: "page", to: "p2" }] },
      { id: "d", t: "button", text: "Go back to the boat", look: "line", does: [{ do: "page", to: "p3" }] }] },
    { id: "p2", name: "The lamp", blocks: [
      { id: "e", t: "picture", icon: "lightbulb", size: "l" },
      { id: "g", t: "text", text: "The match catches. Far out on the water, a ship turns away from the rocks.", size: "l" }, { ...FILL, id: "h" },
      { id: "i", t: "button", text: "Read it again", look: "line", does: [{ do: "page", to: "p1" }] }] },
    { id: "p3", name: "The boat", blocks: [
      { id: "j", t: "picture", icon: "anchor", size: "l" },
      { id: "k", t: "text", text: "The boat is gone. So are the footprints you left in the sand.", size: "l" }, { ...FILL, id: "l" },
      { id: "m", t: "button", text: "Read it again", look: "line", does: [{ do: "page", to: "p1" }] }] }] },

  { name: "Habits", group: "Every day", asks: [["b", "list", "Which habits do you want to keep?"]], icon: "leaf", about: "Small things, seven days a week", look: { foot: true }, pages: [
    { id: "p1", name: "This week", blocks: [{ id: "a", t: "title", text: "This week", rule: true }, { id: "b", t: "week", list: "Read ten pages\nGo outside\nStretch\nIn bed by eleven" }, FILL, { id: "c", t: "bar", of: "b", say: true }, { id: "d", t: "pager", look: "names" }] },
    { id: "p2", name: "This month", blocks: [{ id: "e", t: "month", mark: true }, { id: "f", t: "text", text: "Tap a day when all four were done.", align: "center" }, { ...FILL, id: "g" }, { id: "h", t: "passed", of2: "year" }, { id: "i", t: "pager", look: "names" }] }] },

  { name: "Mood", group: "Every day", asks: [["b", "name", "What do you want to ask yourself?"], ["d", "name", "What do you want to write down?"]], icon: "smiley", about: "One tap a day, seen as a week", pages: [{ id: "p1", name: "Today", blocks: [
    { id: "a", t: "date", look: "line" }, { id: "b", t: "mood", name: "How was today?", again: "day", back: "frame" }, { id: "c", t: "chart", of: "b", name: "Last 7 days" }, FILL,
    { id: "d", t: "note", name: "One good thing", again: "day", size: "m" }] }] },

  { name: "Shopping", group: "Home", asks: [["a", "text", "What is the list called?"]], icon: "basket", about: "Add things on the reader itself", pages: [{ id: "p1", name: "List", blocks: [
    { id: "a", t: "title", text: "Shopping", rule: true }, { id: "b", t: "basket", name: "To buy", rows: 8 }, FILL] }] },

  { name: "Reading log", group: "Learn", asks: [["b", "goal", "How many pages a day?"]], icon: "book-open", about: "Pages a day and what is left", pages: [{ id: "p1", name: "Today", blocks: [
    { id: "b", t: "counter", name: "Pages today", goal: 30, step: 5, show: "ring", again: "day" },
    { id: "c", t: "chart", of: "b", name: "Last 7 days" }, FILL,
    { id: "d", t: "text", text: "Goal reached. Well read!", bold: true, align: "center", back: "black", if: { of: "b", is: "more", n: 30 } }, { id: "e", t: "stars", name: "The book so far", again: "never" }] }] },

  { name: "Dice", group: "Play", asks: [["a", "list", "Who is playing?"], ["b", "n", "How many dice?"]], icon: "dice-five", about: "Two dice and whose turn it is", pages: [{ id: "p1", name: "Table", blocks: [
    { id: "a", t: "turn", name: "Whose turn", list: "Anna\nBen\nCleo", back: "grey" }, FILL, { id: "b", t: "dice", n: 2, sides: "6" }, FILL2,
    { id: "c", t: "button", text: "Roll", icon: "dice-five", does: [{ do: "roll", to: "b" }] }, { id: "d", t: "button", text: "Next player", look: "line", does: [{ do: "next", to: "a" }, { do: "clear", to: "b" }] }] }] },

  { name: "Quiz", group: "Learn", asks: [["a", "list", "Write your questions"]], icon: "question", about: "Your questions, up to four answers", look: { head: true }, pages: [{ id: "p1", name: "Quiz", blocks: [
    { id: "s", t: "space", size: "m" },
    { id: "a", t: "quiz", list: "What is the capital of Peru? = Lima | Quito | Bogotá | La Paz\nWhich planet has the most moons? = Saturn | Mars | Venus | Earth\nWho wrote Frankenstein? = Mary Shelley | Jane Austen | Bram Stoker | Emily Brontë\nHow many strings has a violin? = Four | Five | Six | Seven" }] }] },

  { name: "Road bingo", group: "Play", asks: [["a", "text", "What is your bingo called?"], ["b", "list", "What do you look for?"]], icon: "car", about: "First to a full row wins", pages: [{ id: "p1", name: "Card", blocks: [
    { id: "a", t: "title", text: "Road bingo", align: "center" }, { id: "b", t: "bingo", cols: "4", list: "Red car\nTractor\nBridge\nCow\nWindmill\nChurch\nBus\nRiver\nDog\nFlag\nTunnel\nHorse\nBicycle\nCastle\nTrain\nLake" }, FILL,
    { id: "c", t: "button", text: "New card", look: "line", does: [{ do: "clear", to: "b" }] }] }] },

  { name: "Three in a row", group: "Play", asks: [["c", "name", "Who plays X?"], ["d", "name", "Who plays O?"]], icon: "hash", about: "For two, on one reader", pages: [{ id: "p1", name: "Board", blocks: [
    { id: "a", t: "title", text: "Three in a row", size: "l", align: "center" }, FILL, { id: "b", t: "board" }, FILL2,
    { id: "c", t: "counter", name: "X", step: 1, wide: "half", again: "never" }, { id: "d", t: "counter", name: "O", step: 1, wide: "half", again: "never" }] }] },

  { name: "Split the bill", group: "Tools", asks: [["c", "start", "How many people, most of the time?"], ["d", "before", "Which money sign?"]], icon: "receipt", about: "Type the total, set the people", pages: [{ id: "p1", name: "Bill", blocks: [
    { id: "a", t: "title", text: "Split the bill", rule: true }, { id: "b", t: "counter", name: "Total", step: 1, typed: true, again: "never" },
    { id: "c", t: "counter", name: "People", step: 1, start: 2, again: "never" }, FILL, { id: "d", t: "number", name: "Everyone pays", of: "b", op: "over", by: "c", back: "black" }] }] },

  { name: "Door sign", group: "Tools", asks: [["b", "text", "What does it say when you are free?"], ["d", "text", "And when you are busy?"]], icon: "door", about: "Busy or free, seen from afar", look: { edge: "double" }, pages: [{ id: "p1", name: "Sign", blocks: [
    FILL, { id: "a", t: "picture", icon: "coffee", size: "l", if: { of: "s", is: "less", n: 1 } }, { id: "b", t: "title", text: "Come in", align: "center", if: { of: "s", is: "less", n: 1 } },
    { id: "c", t: "picture", icon: "moon", size: "l", if: { of: "s", is: "more", n: 1 } }, { id: "d", t: "title", text: "Please do not disturb", align: "center", if: { of: "s", is: "more", n: 1 } }, FILL2, { id: "s", t: "switch", name: "Busy" }] }] },

  { name: "Sketch pad", group: "Play", asks: [["b", "n", "How many squares in a row?"]], icon: "paint-brush", about: "Draw with little squares", pages: [{ id: "p1", name: "Page", blocks: [
    { id: "a", t: "title", text: "Sketch", rule: true }, { id: "b", t: "pixels", n: "12" }, FILL, { id: "c", t: "button", text: "Clean sheet", look: "line", does: [{ do: "clear", to: "b" }] }] }] },

  { name: "Workout", group: "Every day", asks: [["b", "list", "Which exercises?"], ["d", "goal", "How many rounds?"]], icon: "barbell", about: "Rounds, exercises and how hard it was", pages: [{ id: "p1", name: "Today", blocks: [
    { id: "a", t: "title", text: "Workout", rule: true }, { id: "b", t: "checklist", list: "20 squats\n10 push-ups\n30 second plank\n20 lunges", again: "day" },
    { id: "c", t: "button", text: "Round done", does: [{ do: "add", n: 1, to: "d" }, { do: "clear", to: "b" }] }, FILL,
    { id: "d", t: "counter", name: "Rounds", goal: 4, show: "icons", icon: "barbell", again: "day" }, { id: "e", t: "scale", name: "How hard", goal: "10", again: "day" }] }] },

  { name: "Plants", group: "Home", asks: [["d", "list", "Which plants, and how often?"], ["b", "date", "When did you last water them?"]], icon: "potted-plant", about: "When did they last get water?", pages: [{ id: "p1", name: "Plants", blocks: [
    { id: "a", t: "picture", icon: "potted-plant", size: "l" }, { id: "b", t: "countdown", name: "watering", count: "since", date: inDays(-3) },
    { id: "c", t: "button", text: "Watered today", icon: "drop", does: [{ do: "today", to: "b" }, { do: "say", text: "The plants say thank you." }] }, FILL, { id: "d", t: "table", list: "Fern = every 2 days\nCactus = once a month\nBasil = every day" }] }] },

  { name: "Phrase book", group: "Learn", asks: [["a", "text", "Which language?"], ["c", "list", "What do you want to say?"]], icon: "chat-circle", about: "Point at it when words fail", look: { head: true }, pages: [
    { id: "p1", name: "Topics", blocks: [{ id: "a", t: "title", text: "Italian" }, { id: "b", t: "menu" }, FILL] },
    { id: "p2", name: "In a café", blocks: [{ id: "c", t: "table", list: "At the counter\nA coffee = un caffè\nThe bill = il conto\nThank you = grazie\nDelicious! = buonissimo!" }, { ...FILL, id: "d" }, { id: "e", t: "button", text: "Back", look: "line", does: [{ do: "back" }] }] },
    { id: "p3", name: "Finding the way", blocks: [{ id: "f", t: "table", list: "Out and about\nWhere is? = dov'è?\nLeft = sinistra\nRight = destra\nThe station = la stazione" }, { ...FILL, id: "g" }, { id: "h", t: "button", text: "Back", look: "line", does: [{ do: "back" }] }] }] },

  { name: "Quote a day", group: "Every day", asks: [["b", "list", "Which lines do you like?"]], icon: "quotes", about: "Your own lines, one for each day", look: { edge: "line", room: "airy" }, pages: [{ id: "p1", name: "Today", blocks: [
    { id: "a", t: "date", look: "line", align: "center" }, FILL, { id: "b", t: "pick", first: "day", size: "l", list: "Begin anywhere.\nSlow is smooth.\nOne page is enough.\nAsk a better question.\nLeave room for luck.\nRest is part of the work.\nMake it, then make it good." }, FILL2, { id: "c", t: "line", look: "drawing", icon: "leaf" }] }] },

  { name: "Year", group: "Tools", icon: "calendar-blank", about: "How far the week, month and year are", pages: [{ id: "p1", name: "Now", blocks: [
    { id: "a", t: "date" }, { id: "b", t: "passed", of2: "week", wide: "half" }, { id: "c", t: "passed", of2: "month", wide: "half" }, { id: "d", t: "passed", of2: "year" }, FILL, { id: "e", t: "month" }] }] },
];
const GROUPS = ["Every day", "Home", "Learn", "Play", "Tools"];
const BLANK = { name: "My app", icon: "star", about: "", pages: [{ id: "p1", name: "Page 1", blocks: [] }] };

/** A copy with ids of its own, so two apps from one template never share anything. */
function copyApp(from) {
  const app = JSON.parse(JSON.stringify(from)), map = {};
  app.pages.forEach(p => { map[p.id] = newId(); p.id = map[p.id]; p.blocks.forEach(b => { map[b.id] = newId(); b.id = map[b.id]; }); });
  const fix = l => (l || []).forEach(a => { if (a.to) a.to = map[a.to] || a.to; });
  app.pages.forEach(p => fix(p.does));
  every(app, b => { for (const k of ["of", "by"]) if (b[k]) b[k] = map[b[k]] || b[k]; if (b.if) b.if.of = map[b.if.of] || b.if.of; fix(b.does); });
  if (app.asks) app.asks = app.asks.map(([id, k, q]) => [map[id], k, q]);
  app.id = newId(); app.v = 2; delete app.group;
  return app;
}

// The blocks, in the order of the Add sheet. `make` is what a new one looks like; `ask` is what can be changed.
const SML = [["s", "S"], ["m", "M"], ["l", "L"]];
const SIZE = { k: "size", label: "Size", kind: "seg", of: [...SML, ["xl", "XL"]] };
const ALIGN = { k: "align", label: "Where", kind: "seg", of: [["left", "Left"], ["center", "Middle"], ["right", "Right"]], or: "left" };
const AGAIN = { k: "again", label: "Start fresh", kind: "seg", of: [["never", "Never"], ["day", "Every day"], ["week", "Every week"]], or: "never" };
const NAME = { k: "name", label: "Name", kind: "text" }, LIST = { k: "list", label: "What is on it", kind: "rows", of: ["Write something"] }, DRAWING = { k: "icon", label: "Drawing or your own photo", kind: "icon" };

const BLOCKS = [
  { group: "Show", t: "title", name: "Title", make: { text: "Title", size: "xl" }, ask: [{ k: "text", label: "Words", kind: "text" }, SIZE, ALIGN, { k: "rule", label: "Line under it", kind: "switch" }] },
  { group: "Show", t: "text", name: "Text", make: { text: "Write something here.", size: "m" }, ask: [{ k: "text", label: "Words", kind: "long", numbers: true }, SIZE, ALIGN, { k: "bold", label: "Bold", kind: "switch" }] },
  { group: "Show", t: "picture", name: "Picture", make: { icon: "heart", size: "m", align: "center" }, ask: [{ k: "photo", kind: "photo" }, { ...DRAWING, label: "Or a drawing" }, { k: "size", label: "Size", kind: "seg", of: SML, when: b => !b.photo }, { ...ALIGN, or: "center", when: b => !b.photo }, { k: "look", label: "Looks like", kind: "seg", of: [["solid", "Filled"], ["outline", "Outline"]], or: "solid", more: true, when: b => !b.photo }] },
  { group: "Show", t: "quote", name: "Quote", make: { text: "One page is enough.", who: "", size: "l" }, ask: [{ k: "text", label: "Words", kind: "long" }, { k: "who", label: "Who said it", kind: "text" }, SIZE] },
  { group: "Show", t: "list", name: "List", make: { list: "First\nSecond\nThird", look: "dots" }, ask: [LIST, { k: "look", label: "In front", kind: "seg", of: [["dots", "Dots"], ["numbers", "Numbers"], ["lines", "Lines"]] }] },
  { group: "Show", t: "table", name: "Two columns", make: { list: "Open = 9 to 5\nSunday = closed" }, ask: [{ k: "list", label: "Rows", kind: "rows", of: ["Left", "Right"] }] },
  { group: "Show", t: "date", name: "Today's date", make: {}, ask: [{ k: "look", label: "Looks like", kind: "seg", of: [["big", "Big number"], ["line", "One line"], ["week", "Week"]], or: "big" }, { ...ALIGN, when: b => b.look === "line" || b.look === "week" }] },
  { group: "Show", t: "month", name: "Month", make: { mark: false }, ask: [{ k: "mark", label: "Tap days to mark them", kind: "switch" }] },
  { group: "Show", t: "countdown", name: "Days until", make: { name: "Holiday", date: inDays(30) }, ask: [{ k: "count", label: "Counts", kind: "seg", of: [["until", "Days until"], ["since", "Days since"]], or: "until" }, { k: "name", label: "What", kind: "text" }, { k: "date", label: "Day", kind: "date" }] },
  { group: "Show", t: "passed", name: "How far the year is", make: { of2: "year" }, ask: [{ k: "of2", label: "Of this", kind: "seg", of: [["week", "Week"], ["month", "Month"], ["year", "Year"]] }] },

  { group: "Tap", t: "button", name: "Button", make: { text: "Tap me", does: [] }, ask: [{ k: "text", label: "Words", kind: "text" }, { k: "does", label: "When tapped", kind: "does" }, { k: "look", label: "Looks like", kind: "seg", of: [["solid", "Black"], ["line", "Outline"], ["plain", "Only words"]], or: "solid", more: true }, { k: "size", label: "Size", kind: "seg", of: SML, or: "m", more: true }, { ...DRAWING, none: true }] },
  { group: "Tap", t: "switch", name: "Switch", make: { name: "Lights" }, ask: [NAME, { k: "on", label: "Starts switched on", kind: "switch" }, AGAIN] },
  { group: "Tap", t: "choice", name: "Choice", make: { name: "Size", list: "Small\nMedium\nLarge", look: "row" }, ask: [NAME, LIST, { k: "look", label: "Looks like", kind: "seg", of: [["row", "Side by side"], ["list", "List"]] }, AGAIN] },
  { group: "Tap", t: "checklist", name: "Checklist", make: { list: "First thing\nSecond thing\nThird thing", again: "never" }, ask: [LIST, { k: "count", label: "Show how many are done", kind: "switch", more: true }, AGAIN] },
  { group: "Tap", t: "basket", name: "Shopping list", make: { name: "To buy", rows: "6" }, ask: [NAME, { k: "rows", label: "Room for", kind: "seg", of: [["4", "4"], ["6", "6"], ["8", "8"], ["10", "10"]] }, AGAIN] },
  { group: "Tap", t: "note", name: "Note", make: { name: "Notes", size: "m" }, ask: [NAME, { k: "size", label: "Size", kind: "seg", of: [["m", "3 lines"], ["l", "9 lines"]] }, AGAIN] },
  { group: "Tap", t: "menu", name: "Page menu", make: {}, ask: [] },

  { group: "Keep track", t: "counter", name: "Counter", make: { name: "Count", step: 1, goal: 0, show: "number", icon: "star", again: "never" }, ask: [NAME, { k: "goal", label: "Goal", kind: "num", note: "0 is no goal" }, { k: "show", label: "Shown as", kind: "seg", of: [["number", "Number"], ["icons", "Drawings"], ["ring", "Ring"]] }, { ...DRAWING, when: b => b.show === "icons" }, { k: "step", label: "One tap adds", kind: "num", when: b => b.show !== "icons" }, { k: "start", label: "Starts at", kind: "num" }, { k: "typed", label: "Tap the number to type it", kind: "switch", when: b => b.show !== "icons" }, AGAIN] },
  { group: "Keep track", t: "week", name: "Week of habits", make: { list: "Read\nWalk" }, ask: [{ ...LIST, label: "Your habits" }] },
  { group: "Keep track", t: "mood", name: "Mood", make: { name: "How was today?", again: "day" }, ask: [NAME, AGAIN] },
  { group: "Keep track", t: "stars", name: "Stars", make: { name: "How good was it?", icon: "star" }, ask: [NAME, DRAWING, AGAIN] },
  { group: "Keep track", t: "scale", name: "Slider", make: { name: "Energy", goal: "10" }, ask: [NAME, { k: "goal", label: "Up to", kind: "seg", of: [["5", "5"], ["10", "10"]] }, AGAIN] },
  { group: "Keep track", t: "bar", name: "Progress", make: {}, ask: [{ k: "of", label: "Fills up with", kind: "which" }, { k: "say", label: "Name and percent", kind: "switch" }] },
  { group: "Keep track", t: "chart", name: "Last 7 days", make: { name: "" }, ask: [{ k: "of", label: "Days of", kind: "which" }, NAME] },
  { group: "Keep track", t: "number", name: "Calculate", make: { name: "Together", op: "plus", n: 0 }, ask: [NAME, { k: "of", label: "Take", kind: "which" }, { k: "op", label: "And", kind: "seg", of: [["plus", "+"], ["minus", "\u2212"], ["times", "\u00D7"], ["over", "\u00F7"]] }, { k: "by", label: "With", kind: "which", none: "A fixed number" }, { k: "n", label: "The number", kind: "num", when: b => !b.by }, { k: "before", label: "In front, like \u20AC", kind: "text" }, { k: "unit", label: "Behind, like km", kind: "text" }] },

  { group: "Play", t: "pick", name: "Pick for me", make: { list: "Yes\nNo\nAsk again later", wait: "Tap to choose", size: "m" }, ask: [LIST, { k: "first", label: "Shows first", kind: "seg", of: [["wait", "A question"], ["day", "One for each day"]], or: "wait" }, { k: "wait", label: "Question", kind: "text", when: b => b.first !== "day" }, { k: "size", label: "Size", kind: "seg", of: SML }] },
  { group: "Play", t: "dice", name: "Dice or coin", make: { n: 2, sides: "6" }, ask: [{ k: "sides", label: "Sides", kind: "seg", of: [["6", "6"], ["10", "10"], ["20", "20"], ["coin", "Coin"]] }, { k: "n", label: "How many", kind: "num", top: 5, low: 1 }] },
  { group: "Play", t: "turn", name: "Whose turn", make: { name: "Whose turn", list: "Anna\nBen" }, ask: [NAME, { ...LIST, label: "Players" }] },
  { group: "Play", t: "cards", name: "Flashcards", make: { list: "Front = Back\nHello = Hallo", size: "m" }, ask: [{ k: "list", label: "Cards", kind: "rows", of: ["Front", "Back"] }, { k: "size", label: "Size", kind: "seg", of: [["m", "M"], ["l", "L"]] }] },
  { group: "Play", t: "quiz", name: "Quiz", make: { list: "Which one is a fruit? = Pear | Leek | Kale" }, ask: [{ k: "list", label: "Questions", kind: "rows", of: ["Question", "Right answer", "Wrong answer", "Wrong answer", "Wrong answer"] }] },
  { group: "Play", t: "bingo", name: "Bingo card", make: { cols: "3", list: "One\nTwo\nThree\nFour\nFive\nSix\nSeven\nEight\nNine" }, ask: [LIST, { k: "cols", label: "In a row", kind: "seg", of: [["3", "3"], ["4", "4"]] }] },
  { group: "Play", t: "board", name: "Three in a row", make: {}, ask: [] },
  { group: "Play", t: "pixels", name: "Drawing board", make: { n: "12" }, ask: [{ k: "n", label: "Squares in a row", kind: "seg", of: [["8", "8"], ["12", "12"], ["16", "16"]] }] },

  { group: "Arrange", t: "line", name: "Line", make: {}, ask: [{ k: "look", label: "Looks like", kind: "seg", of: [["plain", "Line"], ["double", "Double"], ["dashes", "Dashes"], ["dots", "Dots"], ["wave", "Wave"]], or: "plain" }, { k: "look", label: "Or with a drawing", kind: "seg", of: [["drawing", "Drawing in the middle"]] }, { ...DRAWING, when: b => b.look === "drawing" }] },
  { group: "Arrange", t: "space", name: "Space", make: { size: "m" }, ask: [{ k: "size", label: "Size", kind: "seg", of: [...SML, ["fill", "All that is left"]] }] },
  { group: "Arrange", t: "pager", name: "Page arrows", make: {}, ask: [{ k: "look", label: "In the middle", kind: "seg", of: [["numbers", "2 of 4"], ["names", "Name of the page"]], or: "numbers" }] },
];
const KIND = Object.fromEntries(BLOCKS.map(b => [b.t, b]));

/** Everything that can be set on a block: its own fields, then where it stands, what is behind it and when it is there. */
const BACK = { k: "back", label: "Background", kind: "seg", of: [["none", "Nothing"], ["frame", "Frame"], ["paper", "White"], ["grey", "Grey"], ["black", "Black"]], or: "none" };
/** Settings most people never need. They wait under "More options". */
const MORE = ["wide", "back", "if", "step", "start", "typed", "rule", "align", "bold", "first", "before", "unit", "on"];
/** What most apps are made of. The Add sheet opens with these. */
const OFTEN = ["title", "text", "picture", "button", "checklist", "counter", "date", "countdown", "note"];
const NAMES = { full: "Whole row", half: "Half", third: "Third" };
function fieldsOf(b) {
  const w = widths(b.t), all = KIND[b.t].ask.filter(f => !f.when || f.when(b));
  if (w.length > 1) all.push({ k: "wide", label: "How wide", kind: "seg", of: w.map(k => [k, NAMES[k]]), or: "full" });
  if (!["space", "line"].includes(b.t)) all.push(BACK);
  return [...all, { k: "if", label: "Show it", kind: "if" }].map(f => MORE.includes(f.k) ? { ...f, more: true } : f);
}

// How a whole app looks.
const STYLES = [
  ["Plain", {}], ["Bold", { corner: "square", line: "thick" }], ["Card", { corner: "soft", edge: "line", room: "airy" }],
  ["Notebook", { corner: "soft", line: "thin", head: true }], ["Ticket", { corner: "square", line: "thin", edge: "double" }], ["Compact", { corner: "soft", room: "tight", foot: true }],
];
const STYLE = [
  { k: "corner", label: "Corners", kind: "seg", of: [["round", "Round"], ["soft", "Soft"], ["square", "Square"]], or: "round" },
  { k: "line", label: "Lines", kind: "seg", of: [["thin", "Thin"], ["normal", "Normal"], ["thick", "Thick"]], or: "normal" },
  { k: "room", label: "Room around things", kind: "seg", of: [["tight", "Little"], ["normal", "Normal"], ["airy", "A lot"]], or: "normal" },
  { k: "edge", label: "Frame around the page", kind: "seg", of: [["none", "None"], ["line", "Line"], ["double", "Double"]], or: "none" },
  { k: "head", label: "Name at the top", kind: "switch" },
  { k: "foot", label: "Dots for the pages", kind: "switch" },
  { k: "swipe", label: "Swipe to turn the page", kind: "switch" },
];
