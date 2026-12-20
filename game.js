'use strict';

/* Золотая погоня — раннер: мальчик бежит и собирает золото */

const cv = document.getElementById('game');
const ctx = cv.getContext('2d', { alpha: false, desynchronized: true });

let W = 0;
let H = 0;
let DPR = 1;

const GRAVITY = 0.62;
const JUMP_V = 12.6;

const boy = {
  x: 120,
  jumpY: 0, /* высота над землёй */
  vy: 0,
  onGround: true,
  phase: 0,
  invuln: 0,
};

let coins = [];
let rocks = [];
let parts = [];
let stars = [];
let score = 0;
let lives = 3;
let state = 'start'; /* start | play | over */
let t = 0;
let worldSpeed = 6;
let skill = 0.15;      /* насколько хорошо играет игрок, 0..1 */
let difficulty = 0.15; /* сглаженная сложность, подтягивается к skill */
let coinTimer = 40;
let rockTimer = 90;
let boulderWarn = 0; /* секунды до появления катящегося валуна (красный «!») */
let combo = 0;
let comboTimer = 0;
let fogGold = 0;
let gemsRun = 0;
let gemStreak = 0;
let gemBonuses = 0;
let timeWarp = 0;
let featherTime = 0; /* временный двойной прыжок */
let padPrev = [];
let padDown = false;
let duckHeld = false;
let pickups = [];
let pickupTimer = 700;
let drops = [];
let dropTimer = 120;
let meteors = [];
let meteorTimer = 1500;
let menuRects = [];
let pauseRects = [];
let shopRects = [];
let shopParts = []; /* золотые искры при покупке */
let confirmBuy = null; /* предмет, ожидающий подтверждения, или 'all' */
let confirmRects = [];
let floatLabels = []; /* всплывающие «−N» над строкой */
let purchaseLog = []; /* история покупок за сессию */
let shopBackRect = null;
let shopBuyAllRect = null;
let recordsBackRect = null;
let recordsResetRect = null;
let recordsAnim = 0; /* анимация появления медалей */
let confirmReset = false;
let resetYesRect = null;
let resetNoRect = null;
let touchStart = null;
let achScroll = 0;
let achBackRect = null;
/* громкость и настройки */
const storedVol = localStorage.getItem('goldRunnerVolume');
let masterVolume = storedVol === null ? 0.8 : Math.min(1, Math.max(0, Number(storedVol) || 0));
let muted = localStorage.getItem('goldRunnerMute') === '1';
let settingsFrom = 'paused';
let settingsSlider = null;
let settingsMute = null;
let settingsBack = null;
function effectiveVolume() {
  return muted ? 0 : masterVolume;
}
const MODE_NAMES = ['Обычный', 'Испытание', 'Погоня', 'Легенда'];
let mode = Number(localStorage.getItem('goldRunnerMode') || 0);
let chaseGap = 520;
let bossActive = false;
let bossTime = 0;
let bossGap = 280;
let nextBoss = 1200 * 40;
let bossKills = 0;

/* ежедневный забег */
let dailyOn = false;
let missionToastTime = 0;
let missionToastText = '';
let weekNew = false;
let bestNew = false;
let caveInside = false;
let caveClean = false;
let caveCleared = false;
let caveCleans = 0;
const nativeRandom = Math.random;

function todayStamp() {
  const d = new Date();
  return d.getFullYear() * 10000 + (d.getMonth() + 1) * 100 + d.getDate();
}

function yesterdayStamp() {
  const d = new Date();
  d.setDate(d.getDate() - 1);
  return d.getFullYear() * 10000 + (d.getMonth() + 1) * 100 + d.getDate();
}

function mondayStamp() {
  const d = new Date();
  const day = (d.getDay() + 6) % 7; /* 0 = понедельник */
  d.setDate(d.getDate() - day);
  return d.getFullYear() * 10000 + (d.getMonth() + 1) * 100 + d.getDate();
}

function weeklyBest() {
  try {
    const rec = JSON.parse(localStorage.getItem('goldRunnerWeekly') || 'null');
    if (rec && rec.week === mondayStamp()) return rec.best;
  } catch (e) {
    /* повреждённое значение не критично */
  }
  return 0;
}

function dailyRecord() {
  try {
    const rec = JSON.parse(localStorage.getItem('goldRunnerDaily') || 'null');
    if (rec && rec.date === todayStamp()) return rec;
  } catch (e) {
    /* повреждённое значение не критично */
  }
  return { date: todayStamp(), best: 0, claimed: 0, streakDate: 0, streak: 0 };
}

function dailyBest() {
  return dailyRecord().best || 0;
}

function dailyGoldGoal() {
  return 50 + (todayStamp() % 5) * 25;
}

function dailyMetersGoal() {
  return 300 + (todayStamp() % 4) * 100;
}

function dailyComboGoal() {
  return 8 + (todayStamp() % 8);
}

function dailyMissionsDone() {
  const claimed = dailyRecord().claimed || 0;
  let n = 0;
  for (let i = 0; i < 3; i++) if (claimed & (1 << i)) n++;
  return n;
}

function checkDailyMissions() {
  if (!dailyOn || state !== 'play') return;
  const rec = dailyRecord();
  let claimed = rec.claimed || 0;
  const done = [
    score >= dailyGoldGoal(),
    dist >= dailyMetersGoal() * 40,
    bestCombo >= dailyComboGoal(),
  ];
  let changed = false;
  for (let i = 0; i < 3; i++) {
    if (done[i] && !(claimed & (1 << i))) {
      claimed |= 1 << i;
      wallet += 50;
      changed = true;
    }
  }
  if ((claimed & 7) === 7 && !(claimed & 8)) {
    claimed |= 8;
    wallet += 100;
    changed = true;
    missionToastText = 'Все миссии дня выполнены! +100 золота';
    if (rec.streakDate !== todayStamp()) {
      rec.streak = rec.streakDate === yesterdayStamp() ? (rec.streak || 0) + 1 : 1;
      rec.streakDate = todayStamp();
      const streakReward = Math.min(200, 25 * rec.streak);
      wallet += streakReward;
      missionToastText = 'Серия дней ' + rec.streak + '! +' + streakReward + ' золота';
      if (rec.streak % 7 === 0) {
        wallet += 100;
        missionToastText = 'Неделя подряд! +100 золота';
      }
    }
  } else if (changed) {
    missionToastText = 'Миссия дня выполнена! +50 золота';
  }
  if (changed) {
    rec.claimed = claimed;
    rec.date = todayStamp();
    localStorage.setItem('goldRunnerDaily', JSON.stringify(rec));
    saveShop();
    missionToastTime = 180;
    blip(1200, 0.12, 'triangle');
  }
}

function mulberry32(a) {
  return function () {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
const SKINS = [
  { name: 'Классика', robe: '#b6442e', accent: '#ffd94a', belt: '#e8b23a', turban: '#1d5c5c' },
  { name: 'Ночной странник', robe: '#3a4a8c', accent: '#c8d7ff', belt: '#8a9ad0', turban: '#463278' },
  { name: 'Золотой принц', robe: '#c8961e', accent: '#fff0b4', belt: '#e8b23a', turban: '#962828' },
  { name: 'Изумрудный', robe: '#28825a', accent: '#ffd94a', belt: '#e8b23a', turban: '#5a3c1e' },
  { name: 'Радужный', robe: '#b446a0', accent: '#fff0a0', belt: '#ffd94a', turban: '#4682c8' },
];
let skin = Number(localStorage.getItem('goldRunnerSkin') || 0) % SKINS.length;
const SHOP_ITEMS = [
  { name: 'Двойной прыжок', price: 50 },
  { name: 'Щит', price: 100 },
  { name: 'Магнит', price: 50 },
  { name: 'Птица-компаньон', price: 300 },
  { name: 'Радиус питомца +1', price: 200 },
  { name: 'Скин питомца', price: 100 },
];
let wallet = Number(localStorage.getItem('goldRunnerWallet') || 0);
let stock = JSON.parse(localStorage.getItem('goldRunnerStock') || '[0,0,0]');
let shopSel = 0;
let shopTab = Math.max(0, Math.min(1, Number(localStorage.getItem('goldRunnerShopTab') || 0)));
let shopTabRects = [];
let runDouble = false;
let runShield = false;
let runMagnet = false;
let jumpsLeft = 0;
let petOwned = localStorage.getItem('goldRunnerPet') === '1';
let petRadiusLvl = Number(localStorage.getItem('goldRunnerPetRadius') || 0);
let petSkin = Number(localStorage.getItem('goldRunnerPetSkin') || 0);
let petX = 60;
let petY = 120;
let petChain = 0;
let petBonusKind = 0;
let magnetTime = 0;
let petGoldTime = 0;
let petGuard = 0;

/* достижения */
let bestCombo = 0;
let totalGold = Number(localStorage.getItem('goldRunnerTotalGold') || 0);
const ACHIEVEMENTS = [
  { name: 'Первое золото', desc: 'Собрать 100 золота за забег', check: () => score >= 100 },
  { name: 'Комбо-мастер', desc: 'Собрать комбо 16', check: () => bestCombo >= 16 },
  { name: 'Марафонец', desc: 'Пробежать 500 м за забег', check: () => dist >= 500 * 40 },
  { name: 'Коллекционер', desc: 'Накопить 1000 золота всего', check: () => totalGold >= 1000 },
  { name: 'Легенда пустыни', desc: 'Пробежать 1500 м за забег', check: () => dist >= 1500 * 40 },
  { name: 'Туманный охотник', desc: 'Собрать 50 золота в тумане', check: () => fogGold >= 50 },
  { name: 'Боссобойца', desc: 'Пережить босс-секцию', check: () => bossKills > 0 },
  { name: 'Недельный герой', desc: 'Серия 7 дней подряд', check: () => (dailyRecord().streak || 0) >= 7 },
  { name: 'Кристальный коллекционер', desc: 'Собрать 50 самоцветов за забег', check: () => gemsRun >= 50 },
  { name: 'Кристальный шторм', desc: 'Три бонуса серии за забег', check: () => gemBonuses >= 3 },
  { name: 'Пещерный ходок', desc: 'Пройти Кристальную пещеру без урона', check: () => caveCleared },
  { name: 'Пещерный мастер', desc: 'Три чистых сегмента пещеры', check: () => caveCleans >= 3 },
  { name: 'Месячный герой', desc: 'Серия 30 дней подряд', check: () => (dailyRecord().streak || 0) >= 30 },
];
let achMask = Number(localStorage.getItem('goldRunnerAch') || 0);
let achToast = null;
let achToastTime = 0;

function achCount() {
  let n = 0;
  for (let i = 0; i < ACHIEVEMENTS.length; i++) if (achMask & (1 << i)) n++;
  return n;
}

function achProgress(i) {
  const vals = [
    [score, 100],
    [bestCombo, 16],
    [Math.floor(dist / 40), 500],
    [totalGold, 1000],
    [Math.floor(dist / 40), 1500],
    [fogGold, 50],
    [bossKills, 1],
    [dailyRecord().streak || 0, 7],
    [gemsRun, 50],
    [gemBonuses, 3],
    [caveCleared ? 1 : 0, 1],
    [caveCleans, 3],
    [dailyRecord().streak || 0, 30],
  ];
  return vals[i] || [0, 1];
}

function checkAchievements() {
  for (let i = 0; i < ACHIEVEMENTS.length; i++) {
    const bit = 1 << i;
    if (!(achMask & bit) && ACHIEVEMENTS[i].check()) {
      achMask |= bit;
      localStorage.setItem('goldRunnerAch', String(achMask));
      achToast = i;
      achToastTime = 200;
      padRumble(0.35, 180);
    }
  }
}

function saveShop() {
  localStorage.setItem('goldRunnerWallet', String(wallet));
  localStorage.setItem('goldRunnerStock', JSON.stringify(stock));
}

function shopSuccess() {
  blip(990, 0.12, 'triangle');
  padRumble(0.3, 120);
  const r = shopRects.find((rr) => rr.index === shopSel);
  coinBurst(r ? r.x + r.w - 90 : W / 2, r ? r.y + r.h / 2 : H / 2);
}

/* пересыпание золота при покупке */
function coinBurst(x, y) {
  for (let i = 0; i < 14; i++) {
    const a = Math.random() * Math.PI * 2;
    const s = 1 + Math.random() * 2.4;
    shopParts.push({
      x: x,
      y: y,
      vx: Math.cos(a) * s,
      vy: Math.sin(a) * s - 1.5,
      life: 1,
      r: 1.5 + Math.random() * 2.5,
      c: Math.random() < 0.5 ? '#ffd94a' : '#ffb43c',
    });
  }
}

/* выбор строки магазина запоминается между сессиями */
function setShopSel(v) {
  shopSel = Math.max(0, Math.min(SHOP_ITEMS.length - 1, v));
  localStorage.setItem('goldRunnerShopSel', String(shopSel));
}

function canBuyItem(i) {
  const it = SHOP_ITEMS[i];
  if (!it) return false;
  if (i === 3) return !petOwned && wallet >= it.price;
  if (i === 4) return petOwned && petRadiusLvl < 3 && wallet >= it.price;
  if (i === 5) return petOwned && petSkin < 2 && wallet >= it.price;
  return wallet >= it.price;
}

function affordableTotal() {
  let sum = 0;
  for (let i = 0; i < SHOP_ITEMS.length; i++) if (canBuyItem(i)) sum += SHOP_ITEMS[i].price;
  return sum;
}

/* «новое»: доступно и ещё ни разу не куплено */
function isShopNew(i) {
  if (!canBuyItem(i)) return false;
  if (i === 3) return !petOwned;
  if (i === 4) return petRadiusLvl === 0;
  if (i === 5) return petSkin === 0;
  return stock[i] === 0;
}

function shopNewCount() {
  let n = 0;
  for (let i = 0; i < SHOP_ITEMS.length; i++) if (isShopNew(i)) n++;
  return n;
}

/* звук, когда появляется новая доступная покупка */
let lastNewCount = -1;
function checkShopNews() {
  const nc = shopNewCount();
  if (lastNewCount >= 0 && nc > lastNewCount) blip(880, 0.1, 'triangle');
  lastNewCount = nc;
}

/* вкладки веб-магазина: 0 — предметы, 1 — питомец */
function shopListIndices() {
  return SHOP_ITEMS.map((_, i) => i).filter((i) => (i < 3 ? 0 : 1) === shopTab);
}

function shopNewCountTab(tab) {
  let n = 0;
  for (let i = 0; i < SHOP_ITEMS.length; i++) {
    if ((i < 3 ? 0 : 1) === tab && isShopNew(i)) n++;
  }
  return n;
}

/* выбор строки запоминается отдельно для каждой вкладки */
const savedSelByTab = localStorage.getItem('goldRunnerShopSelByTab');
let shopSelByTab = [0, 0];
if (savedSelByTab) {
  const arr = savedSelByTab.split(',').map(Number);
  if (arr.length === 2 && arr.every((v) => !isNaN(v))) shopSelByTab = arr;
}

function setShopTab(newTab) {
  shopSelByTab[shopTab] = shopSel;
  shopTab = newTab;
  localStorage.setItem('goldRunnerShopTab', String(shopTab));
  const list = shopListIndices();
  let target = shopSelByTab[shopTab];
  if (!list.includes(target)) target = list[0];
  setShopSel(target);
  localStorage.setItem('goldRunnerShopSelByTab', shopSelByTab.join(','));
  blip(660, 0.05, 'square');
}

function switchShopTab(dir) {
  setShopTab((shopTab + dir + 2) % 2);
}

/* шаг по списку магазина: на границе списка звук другой */
function shopScrollStep(dir) {
  const list = shopListIndices();
  const pos = Math.max(0, list.indexOf(shopSel));
  const atEnd = (dir > 0 && pos === list.length - 1) || (dir < 0 && pos === 0);
  const np = (pos + dir + list.length) % list.length;
  setShopSel(list[np]);
  blip(atEnd ? 300 : 560, atEnd ? 0.08 : 0.04, 'square');
}

/* покупка со всплывающей ценой «−N» */
function buyWithFx(i, force) {
  const before = wallet;
  buy(i, force);
  if (wallet < before) {
    const r = shopRects.find((rr) => rr.index === i);
    floatLabels.push({
      x: r ? r.x + r.w - 90 : W / 2,
      y: r ? r.y : H / 2,
      text: '\u2212' + (before - wallet),
      life: 1,
    });
  }
}

function logPurchase(name, price) {
  purchaseLog.push({ name: name, price: price });
  if (purchaseLog.length > 5) purchaseLog.shift();
}

function buyAllAffordable(force) {
  if (!force && affordableTotal() >= 200) {
    confirmBuy = 'all';
    blip(660, 0.06, 'square');
    return;
  }
  confirmBuy = null;
  let spent = 0;
  for (let i = 0; i < SHOP_ITEMS.length; i++) {
    if (!canBuyItem(i)) continue;
    const it = SHOP_ITEMS[i];
    wallet -= it.price;
    spent += it.price;
    logPurchase(it.name, it.price);
    if (i === 3) {
      petOwned = true;
      localStorage.setItem('goldRunnerPet', '1');
    } else if (i === 4) {
      petRadiusLvl++;
      localStorage.setItem('goldRunnerPetRadius', String(petRadiusLvl));
    } else if (i === 5) {
      petSkin++;
      localStorage.setItem('goldRunnerPetSkin', String(petSkin));
    } else {
      stock[i]++;
    }
  }
  saveShop();
  if (spent > 0) shopSuccess();
  else blip(160, 0.15, 'square');
}

function buy(i, force) {
  const it = SHOP_ITEMS[i];
  if (!it) return;
  if (!force && confirmBuy !== i && it.price >= 200 && canBuyItem(i)) {
    /* дорогая покупка: сначала подтверждение */
    confirmBuy = i;
    blip(660, 0.06, 'square');
    return;
  }
  confirmBuy = null;
  if (i === 4) {
    if (!petOwned || petRadiusLvl >= 3 || wallet < it.price) {
      blip(160, 0.15, 'square');
      return;
    }
    wallet -= it.price;
    petRadiusLvl++;
    localStorage.setItem('goldRunnerPetRadius', String(petRadiusLvl));
    saveShop();
    logPurchase(it.name, it.price);
    shopSuccess();
    return;
  }
  if (i === 5) {
    if (!petOwned || petSkin >= 2 || wallet < it.price) {
      blip(160, 0.15, 'square');
      return;
    }
    wallet -= it.price;
    petSkin++;
    localStorage.setItem('goldRunnerPetSkin', String(petSkin));
    saveShop();
    logPurchase(it.name, it.price);
    shopSuccess();
    return;
  }
  if (i === 3) {
    if (petOwned) {
      shopSuccess();
      return;
    }
    if (wallet < it.price) {
      blip(160, 0.15, 'square');
      return;
    }
    wallet -= it.price;
    petOwned = true;
    localStorage.setItem('goldRunnerPet', '1');
    saveShop();
    logPurchase(it.name, it.price);
    shopSuccess();
    return;
  }
  if (wallet < it.price) {
    blip(160, 0.15, 'square');
    return;
  }
  wallet -= it.price;
  stock[i]++;
  saveShop();
  logPurchase(it.name, it.price);
  shopSuccess();
}
let duneOffset = 0;
let duneOffset2 = 0;
let groundOffset = 0;
let best = Number(localStorage.getItem('goldRunnerBest') || 0);
let bestMeters = Number(localStorage.getItem('goldRunnerBestMeters') || 0);
let recordPassed = false; /* рекорд по золоту побит в этом забеге */
let bestComboEver = Number(localStorage.getItem('goldRunnerBestCombo') || 0);
let comboRecordPassed = false;
let recordToast = 0; /* баннер «Новый рекорд!» */
let confetti = [];
let medalSoundPlayed = false;

function spawnConfetti(n) {
  if (coarsePointer) n = Math.max(10, Math.round(n / 2)); /* на телефоне меньше частиц */
  const colors = ['#ffd94a', '#ff8a50', '#78dc8c', '#8ab4ff', '#ff8ae0', '#fff2b0'];
  for (let i = 0; i < n; i++) {
    confetti.push({
      x: Math.random() * W,
      y: -10 - Math.random() * 40,
      vx: (Math.random() - 0.5) * 1.6,
      vy: 1.2 + Math.random() * 2.2,
      rot: Math.random() * Math.PI * 2,
      vr: (Math.random() - 0.5) * 0.25,
      w: 4 + Math.random() * 5,
      h: 2 + Math.random() * 3,
      c: colors[Math.floor(Math.random() * colors.length)],
      life: 1,
    });
  }
}

function drawConfetti() {
  for (const c of confetti) {
    ctx.save();
    ctx.globalAlpha = Math.max(0, Math.min(1, c.life));
    ctx.translate(c.x, c.y);
    ctx.rotate(c.rot);
    ctx.fillStyle = c.c;
    ctx.fillRect(-c.w / 2, -c.h / 2, c.w, c.h);
    ctx.restore();
  }
}
let bestGpm = Number(localStorage.getItem('goldRunnerBestGpm') || 0);
let mouseX = -1;
let mouseY = -1;
let pressFlash = 0; /* кадры анимации нажатия кнопки */

/* сброс всех рекордов */
function resetRecords() {
  best = 0;
  bestMeters = 0;
  bestComboEver = 0;
  bestGpm = 0;
  totalGold = 0;
  localStorage.removeItem('goldRunnerBest');
  localStorage.removeItem('goldRunnerBestMeters');
  localStorage.removeItem('goldRunnerBestCombo');
  localStorage.removeItem('goldRunnerBestGpm');
  localStorage.removeItem('goldRunnerTotalGold');
  localStorage.removeItem('goldRunnerWeekly');
}

function hovered(r) {
  return mouseX >= r.x && mouseX <= r.x + r.w && mouseY >= r.y && mouseY <= r.y + r.h;
}

/* строки экрана рекордов и медали за достигнутые пороги */
const MEDAL_COLORS = ['rgba(255,255,255,0.12)', '#c78b4a', '#c8c8d0', '#ffd94a'];

function medalTier(value, tiers) {
  return value >= tiers[2] ? 3 : value >= tiers[1] ? 2 : value >= tiers[0] ? 1 : 0;
}

/* прогресс от прошлого порога к следующему (0..1) */
function medalProgress(value, tiers) {
  const tier = medalTier(value, tiers);
  if (tier >= 3) return 1;
  const lo = tier === 0 ? 0 : tiers[tier - 1];
  const hi = tiers[tier];
  return hi > lo ? Math.min(1, Math.max(0, (value - lo) / (hi - lo))) : 0;
}

function recordRows() {
  return [
    { name: 'Лучший забег', text: best + ' золота', value: best, tiers: [100, 300, 600] },
    { name: 'Метры', text: bestMeters + ' м', value: bestMeters, tiers: [500, 1000, 1500] },
    { name: 'Комбо', text: String(bestComboEver), value: bestComboEver, tiers: [8, 16, 32] },
    { name: 'Золото/мин', text: String(bestGpm), value: bestGpm, tiers: [300, 600, 1000] },
    { name: 'Всего золота', text: String(totalGold), value: totalGold, tiers: [1000, 5000, 20000] },
    { name: 'Неделя', text: String(weeklyBest()), value: weeklyBest(), tiers: [100, 300, 600] },
  ];
}

/* ближайшая медаль: минимальный остаток до следующего порога */
function nextMedalInfo() {
  const rows = recordRows();
  let bestGap = Infinity;
  let bestName = '';
  for (const r of rows) {
    const tier = medalTier(r.value, r.tiers);
    if (tier >= 3) continue;
    const gap = r.tiers[tier] - r.value;
    if (gap < bestGap) {
      bestGap = gap;
      bestName = r.name;
    }
  }
  return bestGap === Infinity ? null : { gap: bestGap, name: bestName };
}
let actx = null;
let last = 0;
let acc = 0;
let dist = 0;
let coarsePointer = false;
let skyCache = { key: '', grad: null };
let groundCache = { key: '', grad: null };
let shake = 0; /* тряска экрана при уроне */
let hurtFlash = 0; /* вспышка экрана */
let flashColor = '#dc1e1e';

/* вспышка экрана: красная при уроне, золотая при бонусе */
function flash(color, strength) {
  flashColor = color;
  hurtFlash = Math.max(hurtFlash, strength);
}
let runSamples = []; /* золото по секундам забега для мини-графика */
let sampleTimer = 0;

/* биомы: палитра меняется каждые 400 м (16000 px) */
const BIOMES = [
  {
    name: 'Ночная пустыня',
    sky: ['#170d33', '#3b2158', '#7a3d24'],
    dune1: '#4a2a45',
    dune2: '#3a2038',
    ground: ['#5a3418', '#2b1708'],
    star: '#ffe9b8',
  },
  {
    name: 'Закатный каньон',
    sky: ['#240e30', '#6e2640', '#d66c34'],
    dune1: '#602838',
    dune2: '#461c2c',
    ground: ['#6e321e', '#32120a'],
    star: '#ffc896',
  },
  {
    name: 'Оазис',
    sky: ['#081c2a', '#144248', '#78a06e'],
    dune1: '#1e5042',
    dune2: '#163c32',
    ground: ['#466432', '#1e3214'],
    star: '#c8ffe0',
  },
  {
    name: 'Золотая шахта',
    sky: ['#1e120a', '#462812', '#965a1e'],
    dune1: '#5a3c1e',
    dune2: '#462d16',
    ground: ['#6e5028', '#281a0a'],
    star: '#ffdc8c',
  },
  {
    name: 'Лунный лес',
    sky: ['#0e122c', '#28305a', '#5a6478'],
    dune1: '#283446',
    dune2: '#1e2838',
    ground: ['#3c463c', '#181e1a'],
    star: '#dcf0ff',
  },
  {
    name: 'Ледяная ночь',
    sky: ['#0a1228', '#1e325a', '#7896b4'],
    dune1: '#283c5a',
    dune2: '#1c2a42',
    ground: ['#465a6e', '#141e2c'],
    star: '#dcf0ff',
  },
  {
    name: 'Кристальная пещера',
    sky: ['#120a22', '#32184a', '#60285a'],
    dune1: '#342454',
    dune2: '#24183c',
    ground: ['#402c54', '#160c1e'],
    star: '#c8fff0',
  },
  {
    name: 'Радужная заря',
    sky: ['#28103c', '#78325a', '#f0a05a'],
    dune1: '#6e3c78',
    dune2: '#50285a',
    ground: ['#784664', '#281428'],
    star: '#fff0c8',
  },
];

function currentBiome() {
  const full = achMask === (1 << ACHIEVEMENTS.length) - 1;
  const pool = full ? BIOMES.length : BIOMES.length - 1;
  return BIOMES[Math.floor(dist / 16000) % pool];
}

/* погода поверх биома */
const WEATHER_NAMES = ['ясно', 'звёздный дождь', 'туман', 'пыль', 'снег', 'кристальный блеск'];
let weather = 0;
let weatherBiome = -1;

function updateWeather() {
  const idx = Math.floor(dist / 16000);
  if (idx === weatherBiome) return;
  weatherBiome = idx;
  weather = Math.floor(Math.random() * 5);
  if (currentBiome().name === 'Ледяная ночь' && Math.random() < 0.5) weather = 4;
  if (currentBiome().name === 'Кристальная пещера' && Math.random() < 0.6) weather = 5;
}

/* случайные события */
const EVENTS = [
  { name: 'Золотая лихорадка', desc: 'Монеты так и сыплются!', dur: 600, speed: 1.1, rock: 2.0, coin: 0.4, bar: 0.3, color: '#ffd94a', music: 1 },
  { name: 'Каменный дождь', desc: 'Камни падают чаще!', dur: 480, speed: 1.0, rock: 0.4, coin: 1.5, bar: 0.12, color: '#d2aa82' },
  { name: 'Песчаная буря', desc: 'Темп замедлен, пыль кругом', dur: 480, speed: 0.68, rock: 1.3, coin: 1.1, bar: 0.12, color: '#e6c88c' },
  { name: 'Попутный ветер', desc: 'Беги быстрее!', dur: 360, speed: 1.35, rock: 1.5, coin: 0.9, bar: 0.12, color: '#8cdcff' },
  { name: 'Затишье', desc: 'Передышка: камней нет', dur: 420, speed: 0.75, rock: 0, coin: 0.8, bar: 0.12, color: '#a0e6aa' },
  { name: 'Метеорный дождь', desc: 'Метеоры и камни летят со всех сторон!', dur: 420, speed: 1.05, rock: 0.45, coin: 1.3, bar: 0.12, color: '#ffaa78', meteor: 1 },
  { name: 'Слитковый бум', desc: 'Больше слитков!', dur: 420, speed: 1.0, rock: 1.3, coin: 0.8, bar: 0.55, color: '#fff0a0' },
  { name: 'Радужный час', desc: 'Золото сыплется дождём!', dur: 480, speed: 1.15, rock: 1.2, coin: 0.35, bar: 0.5, color: '#ffdc8c' },
  { name: 'Кристальный дождь', desc: 'Самоцветы сыплются!', dur: 420, speed: 1.0, rock: 1.2, coin: 0.7, bar: 0.12, gem: 0.35, color: '#8ce6ff' },
];

let curEvent = -1;
let eventTime = 0;
let eventCooldown = 600;
let lastEvent = -1;
let eventWarned = false;

function startEvent() {
  const full = achMask === (1 << ACHIEVEMENTS.length) - 1;
  const pool = full ? EVENTS.length : EVENTS.length - 1;
  let id = Math.floor(Math.random() * pool);
  if (pool > 1 && id === lastEvent) id = (id + 1) % pool;
  lastEvent = id;
  curEvent = id;
  eventTime = EVENTS[id].dur;
  eventWarned = false;
  blip(990, 0.12, 'triangle');
}

function endEvent() {
  curEvent = -1;
  eventTime = 0;
  eventCooldown = 600 + Math.random() * 600;
}

function groundY() {
  return H - Math.max(64, H * 0.12);
}

function resize() {
  /* на телефоне ограничиваем DPR, чтобы не рисовать лишние пиксели */
  coarsePointer = !!(window.matchMedia && window.matchMedia('(pointer: coarse)').matches);
  DPR = Math.min(window.devicePixelRatio || 1, coarsePointer ? 1.5 : 2);
  W = window.innerWidth;
  H = window.innerHeight;
  cv.width = Math.floor(W * DPR);
  cv.height = Math.floor(H * DPR);
  ctx.setTransform(DPR, 0, 0, DPR, 0, 0);
  boy.x = Math.max(80, W * 0.22);
  skyCache.key = '';
  groundCache.key = '';
}

/* мобильное: без контекстного меню по долгому нажатию и с паузой при скрытии вкладки */
cv.addEventListener('contextmenu', (e) => e.preventDefault());
document.addEventListener('visibilitychange', () => {
  if (document.hidden && state === 'play') state = 'paused';
});

function initStars() {
  stars = [];
  /* на маленьком экране меньше звёзд — экономим заливку */
  const count = W * H < 500000 ? 60 : 90;
  for (let i = 0; i < count; i++) {
    stars.push({
      x: Math.random(),
      y: Math.random() * 0.72,
      r: Math.random() * 1.5 + 0.4,
      p: Math.random() * Math.PI * 2,
    });
  }
}

function reset() {
  if (dailyOn) {
    Math.random = mulberry32(todayStamp());
  } else {
    Math.random = nativeRandom;
  }
  if (skin === SKINS.length - 1 && achMask !== (1 << ACHIEVEMENTS.length) - 1) skin = 0;
  if (mode === 3 && achMask !== (1 << ACHIEVEMENTS.length) - 1) mode = 0;
  score = 0;
  lives = mode === 1 ? 1 : 3;
  coins = [];
  rocks = [];
  parts = [];
  coinTimer = 40;
  rockTimer = 90;
  boulderWarn = 0;
  combo = 0;
  comboTimer = 0;
  pickups = [];
  pickupTimer = 700;
  drops = [];
  dropTimer = 120;
  meteors = [];
  meteorTimer = 1500;
  curEvent = -1;
  eventTime = 0;
  eventCooldown = 600 + Math.random() * 300;
  lastEvent = -1;
  t = 0;
  worldSpeed = 6;
  skill = 0.15;
  difficulty = 0.15;
  duneOffset = 0;
  duneOffset2 = 0;
  groundOffset = 0;
  dist = 0;
  shake = 0;
  hurtFlash = 0;
  recordPassed = false;
  comboRecordPassed = false;
  recordToast = 0;
  confetti = [];
  runSamples = [];
  sampleTimer = 0;
  weatherBiome = -1;
  weather = 0;
  chaseGap = 520;
  bossActive = false;
  bossTime = 0;
  bossGap = 280;
  nextBoss = (mode === 3 ? 600 : 1200) * 40;
  bossKills = 0;
  runDouble = stock[0] > 0;
  if (runDouble) stock[0]--;
  runShield = stock[1] > 0;
  if (runShield) stock[1]--;
  runMagnet = stock[2] > 0;
  if (runMagnet) stock[2]--;
  saveShop();
  jumpsLeft = 0;
  petX = boy.x - 55;
  petY = groundY() - 90;
  petChain = 0;
  petBonusKind = 0;
  magnetTime = 0;
  petGoldTime = 0;
  petGuard = 0;
  bestCombo = 0;
  fogGold = 0;
  gemsRun = 0;
  gemStreak = 0;
  gemBonuses = 0;
  timeWarp = 0;
  featherTime = 0;
  weekNew = false;
  bestNew = false;
  caveInside = false;
  caveClean = false;
  caveCleared = false;
  caveCleans = 0;
  boy.jumpY = 0;
  boy.vy = 0;
  boy.onGround = true;
  boy.invuln = 0;
  boy.phase = 0;
  state = 'play';
}

function blip(freq, dur, type) {
  try {
    if (!actx) actx = new (window.AudioContext || window.webkitAudioContext)();
    if (actx.state === 'suspended') actx.resume();
    const o = actx.createOscillator();
    const g = actx.createGain();
    o.type = type || 'sine';
    o.frequency.value = freq;
    g.gain.setValueAtTime(0.06 * effectiveVolume(), actx.currentTime);
    g.gain.exponentialRampToValueAtTime(0.0001, actx.currentTime + dur);
    o.connect(g);
    g.connect(actx.destination);
    o.start();
    o.stop(actx.currentTime + dur);
  } catch (e) {
    /* звук необязателен */
  }
}

/* фоновая музыка: слоистый саундтрек, ускоряется вместе с темпом */
let musicNext = 0;
let musicStep = 0;
let musicGain = null;
let musicDucked = false;

function updateMusicDuck() {
  const duck = state !== 'play';
  if (duck === musicDucked) return;
  musicDucked = duck;
  if (!actx) return;
  if (!musicGain) {
    musicGain = actx.createGain();
    musicGain.gain.value = 1;
    musicGain.connect(actx.destination);
  }
  const now = actx.currentTime;
  musicGain.gain.cancelScheduledValues(now);
  musicGain.gain.setTargetAtTime(duck ? 0 : 1, now, 0.12);
}

function playNote(freq, when, dur, vol, type) {
  try {
    if (!musicGain) {
      musicGain = actx.createGain();
      musicGain.gain.value = 1;
      musicGain.connect(actx.destination);
    }
    const o = actx.createOscillator();
    const g = actx.createGain();
    o.type = type;
    o.frequency.value = freq;
    g.gain.setValueAtTime(Math.max(0.0001, vol * effectiveVolume()), when);
    g.gain.exponentialRampToValueAtTime(0.0001, when + dur);
    o.connect(g);
    g.connect(musicGain);
    o.start(when);
    o.stop(when + dur);
  } catch (e) {
    /* звук необязателен */
  }
}

function musicTick() {
  if (!actx || state !== 'play') return;
  const boost = curEvent >= 0 && EVENTS[curEvent].music ? 1.4 : 1;
  const anticip = curEvent < 0 && eventCooldown < 120;
  const toneMul = curEvent >= 0 ? Math.pow(2, ((curEvent % 7) - 3) / 12) : 1;
  const stepDur = 1 / ((4.0 + Math.min(6, worldSpeed * 0.35)) * boost);
  const chords = [110, 87.31, 130.81, 98];
  const root = chords[Math.floor(t / 240) % 4] * toneMul;
  while (musicNext < actx.currentTime + 0.25) {
    const when = Math.max(musicNext, actx.currentTime);
    const step = musicStep % 8;
    /* слой 1: бас-подложка */
    playNote(root / 2, when, stepDur * 0.9, 0.05, 'sine');
    /* слой 2: пульс на высокой скорости или перед событием */
    if (worldSpeed > 8 || anticip) playNote(root, when, stepDur * 0.5, 0.04, 'triangle');
    /* слой 3: арпеджио на максимальной скорости */
    if (worldSpeed > 11) {
      const arp = [2, 2.5, 3, 2.5][step % 4];
      playNote(root * arp, when, stepDur * 0.4, 0.03, 'sine');
    }
    musicNext += stepDur;
    musicStep++;
  }
}

/* звуковые эффекты из файлов */
const sfx = {};

function loadSfx(name, src, volume) {
  const a = new Audio(src);
  a.preload = 'auto';
  a.volume = volume;
  sfx[name] = a;
}

function playSfx(name, rate) {
  const base = sfx[name];
  if (!base) return;
  try {
    const a = new Audio(base.src);
    a.playbackRate = rate || 1;
    a.volume = base.volume * effectiveVolume();
    const p = a.play();
    if (p && p.catch) p.catch(() => {});
  } catch (e) {
    /* звук необязателен */
  }
}

loadSfx('hurt', 'assets/goldaaa.mp3', 0.8);

function burst(x, y, big) {
  const n = big ? 20 : 12;
  for (let i = 0; i < n; i++) {
    const a = Math.random() * Math.PI * 2;
    const s = Math.random() * 3.2 + 0.8;
    parts.push({
      x,
      y,
      vx: Math.cos(a) * s,
      vy: Math.sin(a) * s - 1.2,
      life: 1,
      r: Math.random() * 2.2 + 1,
      c: Math.random() < 0.5 ? '#ffd94a' : '#fff2b0',
    });
  }
}

function dust(x, y, n) {
  for (let i = 0; i < n; i++) {
    parts.push({
      x: x + (Math.random() - 0.5) * 20,
      y: y - Math.random() * 4,
      vx: (Math.random() - 0.5) * 2 - 1,
      vy: -Math.random() * 1.2,
      life: 0.6,
      r: Math.random() * 2 + 1,
      c: 'rgba(200,160,110,0.8)',
    });
  }
}

/* ---------- ввод ---------- */

function jump() {
  if (state !== 'play') return;
  if (!boy.onGround) {
    if (jumpsLeft > 0) {
      jumpsLeft--;
      boy.vy = JUMP_V * 0.9;
      dust(boy.x, groundY() - boy.jumpY, 4);
      blip(660, 0.08, 'square');
    }
    return;
  }
  boy.vy = JUMP_V;
  boy.onGround = false;
  jumpsLeft = runDouble || featherTime > 0 ? 1 : 0;
  dust(boy.x, groundY(), 6);
  blip(520, 0.08, 'square');
}

window.addEventListener('keydown', (e) => {
  const k = e.key;
  if (state === 'paused') {
    if (k === 'q' || k === 'Q') state = 'start';
    else state = 'play';
    return;
  }
  if (state === 'play' && (k === 'Escape' || k === 'p' || k === 'P')) {
    state = 'paused';
    return;
  }
  if (state === 'settings') {
    if (k === 'ArrowLeft') {
      masterVolume = Math.max(0, Math.round((masterVolume - 0.1) * 10) / 10);
      muted = false;
      localStorage.setItem('goldRunnerVolume', String(masterVolume));
      localStorage.setItem('goldRunnerMute', '0');
      return;
    }
    if (k === 'ArrowRight') {
      masterVolume = Math.min(1, Math.round((masterVolume + 0.1) * 10) / 10);
      muted = false;
      localStorage.setItem('goldRunnerVolume', String(masterVolume));
      localStorage.setItem('goldRunnerMute', '0');
      return;
    }
    if (k === 'm' || k === 'M' || k === 'ь' || k === 'Ь') {
      muted = !muted;
      localStorage.setItem('goldRunnerMute', muted ? '1' : '0');
      return;
    }
    if (k === 'Escape' || k === 'Enter' || k === 's' || k === 'S' || k === 'ы' || k === 'Ы') {
      state = settingsFrom;
      return;
    }
    return;
  }
  if ((k === 's' || k === 'S' || k === 'ы' || k === 'Ы') && state === 'start') {
    settingsFrom = 'start';
    state = 'settings';
    return;
  }
  if (state === 'records') {
    if (confirmReset) {
      if (k === 'Enter') {
        resetRecords();
        confirmReset = false;
      } else if (k === 'Escape') {
        confirmReset = false;
        blip(220, 0.08, 'square');
      }
      return;
    }
    if (k === 'x' || k === 'X' || k === 'ч' || k === 'Ч') {
      confirmReset = true;
      return;
    }
    if (k === 'Escape' || k === 'r' || k === 'R' || k === 'к' || k === 'К' || k === 'Enter') {
      confirmReset = false;
      state = 'start';
    }
    return;
  }
  if ((k === 'r' || k === 'R' || k === 'к' || k === 'К') && (state === 'start' || state === 'over')) {
    recordsAnim = 0;
    medalSoundPlayed = false;
    state = 'records';
    return;
  }
  if (state === 'ach') {
    if (k === 'ArrowDown') {
      achScroll += 38;
      return;
    }
    if (k === 'ArrowUp') {
      achScroll = Math.max(0, achScroll - 38);
      return;
    }
    if (k === 'a' || k === 'A' || k === 'ф' || k === 'Ф' || k === 'Escape' || k === 'b' ||
        k === 'B' || k === 'и' || k === 'И') {
      state = 'start';
    }
    return;
  }
  if ((k === 'a' || k === 'A' || k === 'ф' || k === 'Ф') && (state === 'start' || state === 'over')) {
    state = 'ach';
    return;
  }
  if (state === 'shop') {
    if (confirmBuy !== null) {
      if (k === 'Enter' || k === 'y' || k === 'Y' || k === 'д' || k === 'Д') {
        if (confirmBuy === 'all') buyAllAffordable(true);
        else buyWithFx(confirmBuy, true);
      } else if (k === 'Escape' || k === 'n' || k === 'N' || k === 'т' || k === 'Т') {
        confirmBuy = null;
        blip(220, 0.08, 'square');
      }
      return;
    }
    if (k === 'ArrowUp') {
      shopScrollStep(-1);
      return;
    }
    if (k === 'ArrowDown') {
      shopScrollStep(1);
      return;
    }
    if (k === 'ArrowLeft' || k === 'ArrowRight') {
      switchShopTab(k === 'ArrowRight' ? 1 : -1);
      return;
    }
    if (k === 'Enter') {
      buyWithFx(shopSel);
      return;
    }
    if (k === 'k' || k === 'K' || k === 'л' || k === 'Л') {
      buyAllAffordable();
      return;
    }
    if (k === 'Escape' || k === 'b' || k === 'B' || k === 'и' || k === 'И') {
      state = 'start';
      return;
    }
    return;
  }
  if ((k === 'b' || k === 'B' || k === 'и' || k === 'И') && (state === 'start' || state === 'over')) {
    state = 'shop';
    shopSel = Math.min(SHOP_ITEMS.length - 1, Number(localStorage.getItem('goldRunnerShopSel') || 0));
    if (!shopListIndices().includes(shopSel)) shopSel = shopListIndices()[0];
    return;
  }
  if ((k === 'm' || k === 'M' || k === 'ь' || k === 'Ь') && state !== 'play') {
    const modePool = achMask === (1 << ACHIEVEMENTS.length) - 1 ? 4 : 3;
    mode = (mode + 1) % modePool;
    localStorage.setItem('goldRunnerMode', String(mode));
    return;
  }
  if ((k === 'k' || k === 'K' || k === 'л' || k === 'Л') && state !== 'play') {
    const pool = achMask === (1 << ACHIEVEMENTS.length) - 1 ? SKINS.length : SKINS.length - 1;
    skin = (skin + 1) % pool;
    localStorage.setItem('goldRunnerSkin', String(skin));
    return;
  }
  if ((k === 'd' || k === 'D' || k === 'в' || k === 'В') && state !== 'play') {
    dailyOn = !dailyOn;
    return;
  }
  if (k === 'ArrowDown' || k === 's' || k === 'S' || k === 'ы' || k === 'Ы') {
    e.preventDefault();
    duckHeld = true;
    return;
  }
  if (k === ' ' || k === 'ArrowUp' || k === 'w' || k === 'W' || k === 'ц' || k === 'Ц' || k === 'Enter') {
    e.preventDefault();
    if (state !== 'play') {
      reset();
      return;
    }
    jump();
  }
});

window.addEventListener('keyup', (e) => {
  const k = e.key;
  if (k === 'ArrowDown' || k === 's' || k === 'S' || k === 'ы' || k === 'Ы') duckHeld = false;
});

cv.addEventListener('mousemove', (e) => {
  mouseX = e.clientX;
  mouseY = e.clientY;
});

cv.addEventListener('pointerdown', (e) => {
  e.preventDefault();
  mouseX = e.clientX;
  mouseY = e.clientY;
  pressFlash = 8;
  if (state !== 'play') blip(420, 0.05, 'square');
  if (state === 'paused') {
    for (const b of pauseRects) {
      if (e.clientX >= b.x && e.clientX <= b.x + b.w && e.clientY >= b.y && e.clientY <= b.y + b.h) {
        if (b.action === 1) state = 'start';
        else if (b.action === 2) reset();
        else if (b.action === 3) {
          settingsFrom = 'paused';
          state = 'settings';
        } else state = 'play';
        return;
      }
    }
    state = 'play';
    return;
  }
  if (state === 'settings') {
    if (settingsSlider && e.clientX >= settingsSlider.x && e.clientX <= settingsSlider.x + settingsSlider.w &&
        e.clientY >= settingsSlider.y && e.clientY <= settingsSlider.y + settingsSlider.h) {
      masterVolume = Math.min(1, Math.max(0, Math.round((e.clientX - settingsSlider.x) / settingsSlider.w * 10) / 10));
      muted = false;
      localStorage.setItem('goldRunnerVolume', String(masterVolume));
      localStorage.setItem('goldRunnerMute', '0');
      return;
    }
    if (settingsMute && e.clientX >= settingsMute.x && e.clientX <= settingsMute.x + settingsMute.w &&
        e.clientY >= settingsMute.y && e.clientY <= settingsMute.y + settingsMute.h) {
      muted = !muted;
      localStorage.setItem('goldRunnerMute', muted ? '1' : '0');
      return;
    }
    if (settingsBack && e.clientX >= settingsBack.x && e.clientX <= settingsBack.x + settingsBack.w &&
        e.clientY >= settingsBack.y && e.clientY <= settingsBack.y + settingsBack.h) {
      state = settingsFrom;
    }
    return;
  }
  if (state === 'records') {
    if (confirmReset) {
      if (resetYesRect && e.clientX >= resetYesRect.x && e.clientX <= resetYesRect.x + resetYesRect.w &&
          e.clientY >= resetYesRect.y && e.clientY <= resetYesRect.y + resetYesRect.h) {
        resetRecords();
        confirmReset = false;
        blip(990, 0.1, 'triangle');
        return;
      }
      if (resetNoRect && e.clientX >= resetNoRect.x && e.clientX <= resetNoRect.x + resetNoRect.w &&
          e.clientY >= resetNoRect.y && e.clientY <= resetNoRect.y + resetNoRect.h) {
        confirmReset = false;
        blip(220, 0.08, 'square');
      }
      return;
    }
    if (recordsResetRect && e.clientX >= recordsResetRect.x && e.clientX <= recordsResetRect.x + recordsResetRect.w &&
        e.clientY >= recordsResetRect.y && e.clientY <= recordsResetRect.y + recordsResetRect.h) {
      confirmReset = true;
      return;
    }
    if (recordsBackRect && e.clientX >= recordsBackRect.x && e.clientX <= recordsBackRect.x + recordsBackRect.w &&
        e.clientY >= recordsBackRect.y && e.clientY <= recordsBackRect.y + recordsBackRect.h) {
      state = 'start';
    }
    return;
  }
  if (state === 'shop') {
    if (confirmBuy !== null) {
      for (const cr of confirmRects) {
        if (e.clientX >= cr.x && e.clientX <= cr.x + cr.w && e.clientY >= cr.y && e.clientY <= cr.y + cr.h) {
          if (cr.yes) {
            if (confirmBuy === 'all') buyAllAffordable(true);
            else buyWithFx(confirmBuy, true);
          } else {
            confirmBuy = null;
            blip(220, 0.08, 'square');
          }
          return;
        }
      }
      return;
    }
    for (const tb of shopTabRects) {
      if (e.clientX >= tb.x && e.clientX <= tb.x + tb.w && e.clientY >= tb.y && e.clientY <= tb.y + tb.h) {
        if (tb.tab !== shopTab) setShopTab(tb.tab);
        return;
      }
    }
    touchStart = { x: e.clientX, y: e.clientY };
    return;
  }
  if (state === 'ach') {
    touchStart = { x: e.clientX, y: e.clientY };
    return;
  }
  if (state !== 'play') {
    for (const b of menuRects) {
      if (e.clientX >= b.x && e.clientX <= b.x + b.w && e.clientY >= b.y && e.clientY <= b.y + b.h) {
        if (b.action === 0) {
          state = 'shop';
        } else if (b.action === 1) {
          state = 'ach';
        } else if (b.action === 2) {
          recordsAnim = 0;
          medalSoundPlayed = false;
          state = 'records';
        } else if (b.action === 3) {
          const pool = achMask === (1 << ACHIEVEMENTS.length) - 1 ? 4 : 3;
          mode = (mode + 1) % pool;
          localStorage.setItem('goldRunnerMode', String(mode));
        } else if (b.action === 5) {
          settingsFrom = 'start';
          state = 'settings';
        } else {
          dailyOn = !dailyOn;
        }
        return;
      }
    }
    reset();
    return;
  }
  /* нижняя треть экрана — присед, остальное — прыжок */
  if (e.clientY > H * 0.7) duckHeld = true;
  else jump();
});

cv.addEventListener('pointerup', (e) => {
  duckHeld = false;
  if (!touchStart) return;
  if (state === 'ach') {
    const dy = e.clientY - touchStart.y;
    touchStart = null;
    if (Math.abs(dy) > 30) {
      achScroll = Math.max(0, achScroll - dy);
      return;
    }
    if (achBackRect && e.clientX >= achBackRect.x && e.clientX <= achBackRect.x + achBackRect.w &&
        e.clientY >= achBackRect.y && e.clientY <= achBackRect.y + achBackRect.h) {
      state = 'start';
    }
    return;
  }
  if (state !== 'shop') {
    touchStart = null;
    return;
  }
  const dx = e.clientX - touchStart.x;
  const dy = e.clientY - touchStart.y;
  touchStart = null;
  if (Math.abs(dy) > 30 && Math.abs(dy) > Math.abs(dx)) {
    /* свайп вверх/вниз меняет выбор */
    shopScrollStep(dy > 0 ? 1 : -1);
    return;
  }
  for (const r of shopRects) {
    if (e.clientX >= r.x && e.clientX <= r.x + r.w && e.clientY >= r.y && e.clientY <= r.y + r.h) {
      setShopSel(r.index);
      buyWithFx(r.index);
      return;
    }
  }
  if (shopBuyAllRect && e.clientX >= shopBuyAllRect.x && e.clientX <= shopBuyAllRect.x + shopBuyAllRect.w &&
      e.clientY >= shopBuyAllRect.y && e.clientY <= shopBuyAllRect.y + shopBuyAllRect.h) {
    buyAllAffordable();
    return;
  }
  if (shopBackRect && e.clientX >= shopBackRect.x && e.clientX <= shopBackRect.x + shopBackRect.w &&
      e.clientY >= shopBackRect.y && e.clientY <= shopBackRect.y + shopBackRect.h) {
    state = 'start';
  }
});

cv.addEventListener('pointercancel', () => {
  duckHeld = false;
  touchStart = null;
});

/* колесо мыши: магазин и достижения */
cv.addEventListener(
  'wheel',
  (e) => {
    e.preventDefault();
    if (state === 'shop') {
      shopScrollStep(e.deltaY > 0 ? 1 : -1);
    } else if (state === 'ach') {
      achScroll = Math.max(0, achScroll + (e.deltaY > 0 ? 38 : -38));
    }
  },
  { passive: false }
);

/* ---------- логика ---------- */

function spawnCoinGroup() {
  const n = 3 + Math.floor(Math.random() * 3);
  const isBar = Math.random() < (curEvent >= 0 ? EVENTS[curEvent].bar : 0.12);
  const baseH = 24 + Math.random() * 70;
  const arc = Math.random() < 0.4;
  for (let i = 0; i < n; i++) {
    const h = arc ? baseH + Math.sin((i / Math.max(1, n - 1)) * Math.PI) * 50 : baseH;
    const bar = isBar && i === Math.floor(n / 2);
    const gemChance = curEvent >= 0 ? (EVENTS[curEvent].gem || 0.05) : 0.05;
    coins.push({
      x: W + 40 + i * 34,
      h,
      rot: Math.random() * Math.PI,
      bar: bar,
      gem: !bar && Math.random() < gemChance,
    });
  }
}

function gameOver() {
  state = 'over';
  runSamples.push(score);
  wallet += score;
  totalGold += score;
  localStorage.setItem('goldRunnerTotalGold', String(totalGold));
  if (dailyOn) {
    const rec = dailyRecord();
    if (score > (rec.best || 0)) rec.best = score;
    rec.date = todayStamp();
    localStorage.setItem('goldRunnerDaily', JSON.stringify(rec));
  }
  if (score > weeklyBest()) {
    localStorage.setItem('goldRunnerWeekly', JSON.stringify({ week: mondayStamp(), best: score }));
    wallet += 50; /* награда за недельный рекорд */
    weekNew = true;
  }
  saveShop();
  checkAchievements();
  if (bestCombo > bestComboEver) {
    bestComboEver = bestCombo;
    localStorage.setItem('goldRunnerBestCombo', String(bestComboEver));
  }
  const runMeters = Math.floor(dist / 40);
  if (runMeters > bestMeters) {
    bestMeters = runMeters;
    localStorage.setItem('goldRunnerBestMeters', String(bestMeters));
  }
  recordGpm();
  if (score > best) {
    bestNew = true;
    best = score;
    localStorage.setItem('goldRunnerBest', String(best));
  }
}

function update(dt) {
  t += dt;
  if (pressFlash > 0) pressFlash -= dt;
  if (shake > 0) shake = Math.max(0, shake - dt * (0.4 + shake * 0.08));
  if (hurtFlash > 0) hurtFlash = Math.max(0, hurtFlash - dt * 0.05);
  if (recordToast > 0) recordToast = Math.max(0, recordToast - dt);
  if (recordsAnim < 30) recordsAnim += dt;
  if (state === 'records' && !medalSoundPlayed && recordsAnim >= 20) {
    medalSoundPlayed = true;
    if (recordRows().some((r) => medalTier(r.value, r.tiers) === 3)) blip(1568, 0.15, 'triangle');
  }
  for (let i = confetti.length - 1; i >= 0; i--) {
    const c = confetti[i];
    c.x += c.vx * dt;
    c.y += c.vy * dt;
    c.rot += c.vr * dt;
    c.life -= 0.004 * dt;
    if (c.life <= 0 || c.y > H + 20) confetti.splice(i, 1);
  }

  for (let i = parts.length - 1; i >= 0; i--) {
    const p = parts[i];
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vy += 0.12 * dt;
    p.life -= 0.025 * dt;
    if (p.life <= 0) parts.splice(i, 1);
  }

  for (let i = shopParts.length - 1; i >= 0; i--) {
    const p = shopParts[i];
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vy += 0.12 * dt;
    p.life -= 0.02 * dt;
    if (p.life <= 0) shopParts.splice(i, 1);
  }

  for (let i = floatLabels.length - 1; i >= 0; i--) {
    const fl = floatLabels[i];
    fl.y -= 0.5 * dt;
    fl.life -= 0.015 * dt;
    if (fl.life <= 0) floatLabels.splice(i, 1);
  }

  if (achToastTime > 0) {
    achToastTime -= dt;
    if (achToastTime <= 0) achToast = null;
  }
  if (missionToastTime > 0) missionToastTime -= dt;

  if (state !== 'play') {
    boy.phase += dt * 0.1;
    return;
  }

  const gy = groundY();

  if (!recordPassed && best > 0 && score > best) {
    recordPassed = true;
    recordToast = 180;
    flash(currentBiome().star, 0.5);
    fanfare();
    spawnConfetti(60);
  }

  if (curEvent >= 0) {
    eventTime -= dt;
    if (eventTime <= 0) endEvent();
  } else {
    eventCooldown -= dt;
    if (!eventWarned && eventCooldown < 120) {
      eventWarned = true;
      blip(520, 0.1, 'triangle');
    }
    if (eventCooldown <= 0) startEvent();
  }

  difficulty += (skill - difficulty) * Math.min(1, 0.02 * dt);
  worldSpeed = 5.5 + difficulty * 7;
  if (curEvent >= 0) worldSpeed *= EVENTS[curEvent].speed;
  if (timeWarp > 0) {
    timeWarp = Math.max(0, timeWarp - dt);
    worldSpeed *= 0.6;
  }
  if (magnetTime > 0) magnetTime = Math.max(0, magnetTime - dt);
  if (featherTime > 0) featherTime = Math.max(0, featherTime - dt);

  if (mode === 2) {
    chaseGap -= (0.4 + difficulty * 2.2) * dt;
    if (chaseGap <= 0) {
      chaseGap = 0;
      shake = 14;
      flash('#dc1e1e', 0.8);
      gameOver();
      return;
    }
  }
  boy.phase += dt * (0.16 + worldSpeed * 0.012);

  duneOffset += worldSpeed * 0.15 * dt;
  duneOffset2 += worldSpeed * 0.3 * dt;
  groundOffset = (groundOffset + worldSpeed * dt) % 40;
  dist += worldSpeed * dt;
  if ((sampleTimer += dt) >= 60) {
    sampleTimer -= 60;
    runSamples.push(score);
    if (runSamples.length > 240) runSamples.shift();
  }
  updateWeather();

  /* Кристальная пещера без урона */
  const inCave = currentBiome().name === 'Кристальная пещера';
  if (inCave && !caveInside) caveClean = true;
  if (!inCave && caveInside && caveClean) {
    caveCleared = true;
    caveCleans++;
    const caveReward = 100 * Math.min(3, caveCleans);
    wallet += caveReward;
    saveShop();
    missionToastText = 'Пещера пройдена без урона! +' + caveReward + ' золота';
    missionToastTime = 180;
    blip(1200, 0.12, 'triangle');
  }
  caveInside = inCave;

  /* босс-секция: гигантский валун раз в 1200 м */
  if (mode !== 2 && !bossActive && dist >= nextBoss) {
    bossActive = true;
    bossTime = 720;
    bossGap = 280;
    padRumble(0.4, 300);
    nextBoss = dist + (mode === 3 ? 600 : 1200) * 40;
    blip(990, 0.12, 'triangle');
  }
  if (bossActive) {
    bossTime -= dt;
    bossGap -= (1.0 + difficulty * 2.2) * dt;
    if (bossGap <= 0) {
      bossGap = 0;
      bossActive = false;
      padRumble(0.8, 400);
      lives--;
      shake = 12;
      flash('#dc1e1e', 0.6);
      boy.invuln = 70;
      combo = 0;
      comboTimer = 0;
      if (lives <= 0) {
        gameOver();
        return;
      }
      blip(160, 0.18, 'square');
    } else if (bossTime <= 0) {
      bossActive = false;
      bossKills++;
      score += mode === 3 ? 200 : 100;
      burst(boy.x, groundY() - 60, true);
      blip(1200, 0.12, 'triangle');
    }
  }

  /* прыжок */
  boy.jumpY += boy.vy * dt;
  boy.vy -= GRAVITY * dt;
  if (boy.jumpY <= 0) {
    if (!boy.onGround) dust(boy.x, gy, 8);
    boy.jumpY = 0;
    boy.vy = 0;
    boy.onGround = true;
    jumpsLeft = 0;
  }

  if (petOwned) {
    const targetX = boy.x - 55;
    const targetY = gy - boy.jumpY - 70 + Math.sin(t * 0.08) * 10;
    petX += (targetX - petX) * Math.min(1, 0.08 * dt);
    petY += (targetY - petY) * Math.min(1, 0.08 * dt);
    if (petGoldTime > 0) {
      petGoldTime = Math.max(0, petGoldTime - dt);
    } else if (Math.random() < 0.0006 * dt) {
      petGoldTime = 300;
      blip(1200, 0.12, 'triangle');
    }
    if (petGuard > 0) petGuard = Math.max(0, petGuard - dt);
  }

  if (boy.invuln > 0) boy.invuln -= dt;

  if (comboTimer > 0) {
    comboTimer -= dt;
    if (comboTimer <= 0) combo = 0;
  }

  /* золото */
  coinTimer -= dt;
  if (coinTimer <= 0) {
    spawnCoinGroup();
    coinTimer = (Math.max(25, 65 - difficulty * 30) + Math.random() * 40) *
      (curEvent >= 0 ? EVENTS[curEvent].coin : 1) * (bossActive ? 0.7 : 1);
  }

  /* камни */
  if (boulderWarn > 0) {
    /* валун объявлен: красный «!» висит ровно 3 секунды, потом он выезжает */
    boulderWarn -= dt;
    if (boulderWarn <= 0) {
      boulderWarn = 0;
      const bw = 42 + Math.random() * 10; /* валун стал чуть больше */
      rocks.push({ x: W + 60, w: bw, h: bw, type: 4 });
      rockTimer = (Math.max(48, 130 - difficulty * 70) + Math.random() * 25) *
        (curEvent >= 0 ? EVENTS[curEvent].rock || 1 : 1) * (bossActive ? 0.6 : 1);
    }
  }
  rockTimer -= dt;
  if (rockTimer <= 0 && !(curEvent >= 0 && EVENTS[curEvent].rock <= 0)) {
    const roll = Math.random();
    if (roll < 0.5) {
      rocks.push({ x: W + 60, w: 26 + Math.random() * 18, h: 22 + Math.random() * 14, type: 0 });
    } else if (roll < 0.72) {
      /* кактус */
      rocks.push({ x: W + 60, w: 22 + Math.random() * 12, h: 52 + Math.random() * 24, type: 1 });
    } else if (roll < 0.88) {
      /* змея */
      rocks.push({ x: W + 60, w: 38 + Math.random() * 18, h: 16, type: 2 });
    } else if (roll < 0.96) {
      /* яма */
      rocks.push({ x: W + 60, w: 46 + Math.random() * 30, h: 2, type: 3 });
    } else {
      /* катящийся валун: сначала предупреждение, сам он появится через 3 с */
      boulderWarn = 180;
      rockTimer = 1e9; /* обычные камни подождут валуна */
    }
    if (boulderWarn <= 0 && currentBiome().name === 'Кристальная пещера' && Math.random() < 0.45) {
      if (Math.random() < 0.4) {
        /* летучая мышь: летит волной */
        rocks[rocks.length - 1] = { x: W + 60, w: 34, h: 64, bottom: 40, type: 7, gold: Math.random() < 0.2 };
      } else if (Math.random() < 0.5) {
        /* сталактит: под ним нужно пригнуться */
        rocks[rocks.length - 1] = {
          x: W + 60, w: 30 + Math.random() * 16, h: 99 + Math.random() * 20, bottom: 44, type: 5,
        };
      } else {
        /* сталагмит: перепрыгнуть */
        rocks[rocks.length - 1] = {
          x: W + 60, w: 26 + Math.random() * 14, h: 34 + Math.random() * 18, bottom: 0, type: 6,
        };
      }
    }
    if (boulderWarn <= 0) {
      rockTimer = (Math.max(48, 130 - difficulty * 70) + Math.random() * 25) *
        (curEvent >= 0 ? EVENTS[curEvent].rock || 1 : 1) * (bossActive ? 0.6 : 1);
    }
  }

  const bx = boy.x;
  const feet = gy - boy.jumpY;

  for (let i = coins.length - 1; i >= 0; i--) {
    const c = coins[i];
    c.x -= worldSpeed * dt;
    c.rot += 0.06 * dt;
    if (runMagnet || magnetTime > 0) {
      const targetH = boy.jumpY + 32;
      if (Math.abs(c.x - boy.x) < 140 && Math.abs(c.h - targetH) < 140) {
        c.h += (targetH - c.h) * Math.min(1, 0.3 * dt);
      }
    }
    if (petOwned) {
      const petR = 160 + petRadiusLvl * 60;
      const dxp = petX - c.x;
      const dyp = petY - (gy - c.h);
      if (dxp * dxp + dyp * dyp < petR * petR) {
        const k = Math.min(1, 0.06 * dt);
        c.x += dxp * k;
        c.h -= dyp * k;
      }
    }
    if (petOwned) {
      const pcy = gy - c.h;
      if (Math.abs(c.x - petX) < 60 && Math.abs(pcy - petY) < 60) {
        const pv = (c.bar ? 5 : 1) * (weather === 2 ? 2 : 1) * (petGoldTime > 0 ? 2 : 1);
        score += pv;
        if (weather === 2) fogGold += pv;
        burst(c.x, pcy, c.bar);
        petChain++;
        if (petChain >= 10) {
          /* награда за серию: золото -> магнит -> звезда */
          petChain = 0;
          if (petBonusKind === 0) score += 15;
          else if (petBonusKind === 1) magnetTime = 600;
          else boy.invuln = Math.max(boy.invuln, 180);
          petBonusKind = (petBonusKind + 1) % 3;
          blip(1200, 0.12, 'triangle');
        }
        coins.splice(i, 1);
        continue;
      }
    }
    if (c.x < -50) {
      skill = Math.max(0, skill - 0.006);
      coins.splice(i, 1);
      continue;
    }
    const cy = gy - c.h;
    if (Math.abs(c.x - bx) < 28 && cy > feet - 60 && cy < feet + 10) {
      const mult = Math.min(5, 1 + Math.floor(combo / 8));
      const gained = (c.gem ? 10 : c.bar ? 5 : 1) * mult * (weather === 2 ? 2 : 1);
      score += gained;
      if (weather === 2) fogGold += gained;
      if (c.gem) {
        gemsRun++;
        gemStreak++;
        if (gemStreak >= 5) {
          /* кристальная серия: бонус за 5 самоцветов подряд */
          gemStreak = 0;
          gemBonuses++;
          score += 25;
          blip(1800, 0.14, 'triangle');
        }
      } else {
        gemStreak = 0;
      }
      combo += c.gem ? 2 : 1;
      comboTimer = 120;
      bestCombo = Math.max(bestCombo, combo);
      checkComboRecord();
      if (mode === 2) chaseGap = Math.min(600, chaseGap + (c.bar ? 30 : 12));
      skill = skill + (c.bar ? 0.03 : 0.008);
      burst(c.x, cy, c.bar || c.gem);
      if (c.gem) blip(1600, 0.12, 'triangle');
      else blip(c.bar ? 990 : 700, 0.1, 'triangle');
      coins.splice(i, 1);
    }
  }

  for (let i = rocks.length - 1; i >= 0; i--) {
    const r = rocks[i];
    r.x -= worldSpeed * dt;
    if (r.type === 4) r.x -= 1.5 * dt; /* катящийся валун догоняет быстрее */
    if (r.type === 7) {
      /* летучая мышь: волнообразный полёт */
      r.bottom = 40 + Math.sin(r.x * 0.02) * 26;
      r.h = r.bottom + 24;
      if (!r.squeaked && r.x < W - 20) {
        r.squeaked = true;
        blip(2400, 0.05, 'sine');
      }
    }
    if (r.x < -80) {
      rocks.splice(i, 1);
      continue;
    }
    const rTop = gy - r.h;
    const bx1 = bx - 12;
    const bx2 = bx + 14;
    const by2 = feet - 2;
    const boyTop = feet - ((duckHeld || padDown) ? 35 : 65);
    const hit = r.type === 3
      ? boy.jumpY < 6 && r.x + r.w > bx1 && r.x < bx2
      : r.type === 5
        ? r.x + r.w > bx1 && r.x < bx2 && boyTop < gy - r.bottom
        : r.type === 7
          ? r.x + r.w > bx1 && r.x < bx2 && by2 > gy - (r.bottom + 24) && boyTop < gy - r.bottom
          : r.x + r.w > bx1 && r.x < bx2 && by2 > rTop;
    if (hit) {
      rocks.splice(i, 1);
      if (r.type === 7 && r.gold) {
        /* золотая мышь: бонус вместо урона */
        score += 30;
        flash('#ffd94a', 0.4);
        blip(1400, 0.12, 'triangle');
        burst(r.x + r.w / 2, gy - r.bottom, true);
        continue;
      }
      if (runShield && boy.invuln <= 0) {
        runShield = false;
        boy.invuln = 70;
        burst(r.x + r.w / 2, gy - r.h, true);
        blip(990, 0.12, 'triangle');
        continue;
      }
      if (petOwned && petGuard <= 0 && boy.invuln <= 0) {
        /* питомец-щит */
        petGuard = 600;
        boy.invuln = 50;
        burst(r.x + r.w / 2, gy - r.h, true);
        blip(990, 0.12, 'triangle');
        continue;
      }
      if (boy.invuln <= 0) {
        lives--;
        shake = 10;
        flash('#dc1e1e', 0.6);
        boy.invuln = 70;
        skill = Math.max(0, skill - 0.22);
        combo = 0;
        comboTimer = 0;
        gemStreak = 0;
        caveClean = false;
        padRumble(0.5, 220);
        if (mode === 2) chaseGap = Math.max(0, chaseGap - 120);
        dust(r.x, gy - 10, 10);
        if (lives <= 0) {
          /* звук смерти: тот же семпл, но медленно и низко, плюс затухающий аккорд */
          playSfx('hurt', 0.55);
          blip(320, 0.5, 'sawtooth');
          blip(210, 0.8, 'sawtooth');
          gameOver();
        } else {
          /* звук урона */
          playSfx('hurt', 1);
          blip(160, 0.18, 'square');
        }
      }
    }
  }

  /* падающие капли в Кристальной пещере и сосульки в Ледяной ночи */
  if (currentBiome().name === 'Кристальная пещера' || currentBiome().name === 'Ледяная ночь') {
    dropTimer -= dt;
    if (dropTimer <= 0) {
      drops.push({ x: 40 + Math.random() * (W - 80), y: -10, vy: 3 + difficulty * 2 });
      dropTimer = 50 + Math.random() * 90;
    }
  }
  for (let i = drops.length - 1; i >= 0; i--) {
    const d = drops[i];
    d.y += d.vy * dt;
    if (d.y >= gy) {
      drops.splice(i, 1);
      for (let k = 0; k < 4; k++) {
        parts.push({
          x: d.x,
          y: gy,
          vx: (Math.random() - 0.5) * 3,
          vy: -Math.random() * 2.5,
          life: 0.5,
          r: Math.random() * 1.8 + 1,
          c: '#8ce6ff',
        });
      }
      continue;
    }
    const boyH = (duckHeld || padDown) ? 35 : 65;
    const feetY = gy - boy.jumpY;
    if (d.x > boy.x - 14 && d.x < boy.x + 14 && d.y > feetY - boyH && d.y < feetY + 4) {
      drops.splice(i, 1);
      if (boy.invuln > 0) continue;
      lives--;
      shake = 10;
      flash('#dc1e1e', 0.6);
      boy.invuln = 70;
      combo = 0;
      comboTimer = 0;
      caveClean = false;
      padRumble(0.5, 220);
      if (lives <= 0) {
        blip(210, 0.8, 'sawtooth');
        gameOver();
        return;
      }
      blip(160, 0.18, 'square');
    }
  }

  /* бонусы в забеге */
  pickupTimer -= dt;
  if (pickupTimer <= 0) {
    pickups.push({
      x: W + 40,
      h: 60 + Math.random() * 90,
      type: Math.floor(Math.random() * 6),
    });
    pickupTimer = 900 + Math.random() * 600;
  }
  for (let i = pickups.length - 1; i >= 0; i--) {
    const p = pickups[i];
    p.x -= worldSpeed * dt;
    if (p.x < -40) {
      pickups.splice(i, 1);
      continue;
    }
    const py = gy - p.h;
    if (Math.abs(p.x - bx) < 30 && py > feet - 70 && py < feet + 14) {
      if (p.type === 0) {
        boy.invuln = 300;
      } else if (p.type === 1) {
        score += 10;
      } else if (p.type === 2) {
        timeWarp = 300;
      } else if (p.type === 3) {
        lives = Math.min(3, lives + 1);
      } else if (p.type === 4) {
        /* золотая жила: волна монет впереди */
        for (let j = 0; j < 7; j++) {
          coins.push({
            x: bx + 200 + j * 46,
            h: 45 + Math.sin((j / 6) * Math.PI) * 75,
            rot: 0,
            bar: false,
            gem: j === 3,
          });
        }
      } else {
        /* перо: двойной прыжок на 15 секунд */
        featherTime = 900;
      }
      burst(p.x, py, true);
      blip(p.type === 0 ? 1200 : 900, 0.12, 'triangle');
      flash(currentBiome().star, 0.35);
      pickups.splice(i, 1);
    }
  }

  /* золотой метеор: редкая россыпь золота с неба */
  if (curEvent >= 0 && EVENTS[curEvent].meteor) meteorTimer = Math.min(meteorTimer, 25);
  meteorTimer -= dt;
  if (meteorTimer <= 0) {
    meteors.push({ x: W * 0.7 + Math.random() * W * 0.25, y: -30, vx: -1.2, vy: 2.2 + Math.random() });
    meteorTimer = 1600 + Math.random() * 1200;
  }
  for (let i = meteors.length - 1; i >= 0; i--) {
    const m = meteors[i];
    m.x += m.vx * dt;
    m.y += m.vy * dt;
    m.vy += 0.08 * dt;

    /* предупреждение перед ударом */
    if (!m.warned && m.y > gy - 220 && m.y > 0) {
      m.warned = true;
      blip(180, 0.12, 'square');
    }

    /* метеор опасен: попадание отнимает жизнь */
    const boyH = (duckHeld || padDown) ? 35 : 65;
    const feet = gy - boy.jumpY;
    if (m.x > boy.x - 26 && m.x < boy.x + 26 && m.y > feet - boyH - 12 && m.y < feet + 8) {
      burst(m.x, m.y, true);
      shake = 12;
      flash('#dc1e1e', 0.7);
      if (boy.invuln <= 0) {
        if (runShield) {
          runShield = false;
          boy.invuln = 50;
          blip(990, 0.12, 'triangle');
        } else {
          lives--;
          boy.invuln = 70;
          combo = 0;
          comboTimer = 0;
          padRumble(0.6, 250);
          if (lives <= 0) {
            blip(210, 0.8, 'sawtooth');
            gameOver();
            return;
          }
        }
      }
      meteors.splice(i, 1);
      continue;
    }

    if (m.y >= gy - 12) {
      burst(m.x, gy - 20, true);
      flash('#ffd94a', 0.45);
      blip(320, 0.2, 'sawtooth');
      for (let j = 0; j < 5; j++) {
        coins.push({
          x: m.x - 60 + j * 30,
          h: 30 + Math.sin((j / 4) * Math.PI) * 60,
          rot: 0,
          bar: j === 2,
          gem: j === 1 || j === 3,
        });
      }
      meteors.splice(i, 1);
      /* иногда после падения начинается метеорный дождь */
      if (Math.random() < 0.35) {
        for (let k = 0; k < 2; k++) {
          meteors.push({ x: W * 0.65 + Math.random() * W * 0.3, y: -40 - k * 140, vx: -1.2, vy: 2.4 + Math.random() });
        }
      }
    }
  }
}

/* ---------- отрисовка ---------- */

function rr(x, y, w, h, r) {
  ctx.beginPath();
  ctx.moveTo(x + r, y);
  ctx.arcTo(x + w, y, x + w, y + h, r);
  ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r);
  ctx.arcTo(x, y, x + w, y, r);
  ctx.closePath();
}

function drawDunes(gy) {
  ctx.fillStyle = currentBiome().dune1;
  ctx.beginPath();
  ctx.moveTo(0, gy);
  const o1 = duneOffset % 320;
  for (let x = -o1; x < W + 320; x += 320) {
    ctx.quadraticCurveTo(x + 160, gy - 55, x + 320, gy);
  }
  ctx.lineTo(W, gy);
  ctx.closePath();
  ctx.fill();

  ctx.fillStyle = currentBiome().dune2;
  ctx.beginPath();
  ctx.moveTo(0, gy);
  const o2 = duneOffset2 % 240;
  for (let x = -o2; x < W + 240; x += 240) {
    ctx.quadraticCurveTo(x + 120, gy - 28, x + 240, gy);
  }
  ctx.lineTo(W, gy);
  ctx.closePath();
  ctx.fill();
}

function drawLeg(s, color) {
  ctx.strokeStyle = color;
  ctx.lineWidth = 6;
  ctx.lineCap = 'round';
  const hipX = -2;
  const hipY = -20;
  const footX = hipX + s * 13;
  const footY = -2;
  const kneeX = hipX + s * 7 + 3;
  const kneeY = -11 + Math.abs(s) * 2;
  ctx.beginPath();
  ctx.moveTo(hipX, hipY);
  ctx.quadraticCurveTo(kneeX, kneeY, footX, footY);
  ctx.stroke();

  ctx.fillStyle = '#1a2233';
  ctx.beginPath();
  ctx.ellipse(footX + 3, footY, 6, 3, 0, 0, Math.PI * 2);
  ctx.fill();
}

function drawArm(s, color) {
  ctx.strokeStyle = color;
  ctx.lineWidth = 4.5;
  ctx.lineCap = 'round';
  const shX = 2;
  const shY = -42;
  ctx.beginPath();
  ctx.moveTo(shX, shY);
  ctx.quadraticCurveTo(shX + 4 + s * 4, shY + 9, shX + 2 - s * 8, shY + 18);
  ctx.stroke();
}

function drawHead() {
  ctx.strokeStyle = '#f0b98e';
  ctx.lineWidth = 5;
  ctx.beginPath();
  ctx.moveTo(1, -46);
  ctx.lineTo(2, -50);
  ctx.stroke();

  ctx.fillStyle = '#f0b98e';
  ctx.beginPath();
  ctx.arc(3, -56, 10.5, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#231a14';
  ctx.beginPath();
  ctx.arc(2, -58, 10.5, Math.PI * 0.9, Math.PI * 2.0);
  ctx.fill();

  ctx.fillStyle = SKINS[skin].turban;
  ctx.beginPath();
  ctx.ellipse(2, -63, 11, 6.5, 0, Math.PI, 0);
  ctx.fill();

  ctx.fillStyle = '#f3e9d2';
  ctx.beginPath();
  ctx.arc(-2, -65.5, 1.3, 0, Math.PI * 2);
  ctx.fill();
  ctx.beginPath();
  ctx.arc(4, -67, 1.3, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#2b1a12';
  ctx.beginPath();
  ctx.arc(9, -57, 1.5, 0, Math.PI * 2);
  ctx.fill();

  ctx.strokeStyle = '#8a4a2a';
  ctx.lineWidth = 1.4;
  ctx.beginPath();
  ctx.arc(8, -53, 3.2, 0.1 * Math.PI, 0.8 * Math.PI);
  ctx.stroke();

  ctx.fillStyle = 'rgba(230,110,90,0.5)';
  ctx.beginPath();
  ctx.arc(9.5, -53, 2, 0, Math.PI * 2);
  ctx.fill();
}

function drawBoySide() {
  const gy = groundY();
  const by = gy - boy.jumpY;

  const sh = Math.max(0.25, 1 - boy.jumpY / 160);
  ctx.fillStyle = 'rgba(0,0,0,0.35)';
  ctx.beginPath();
  ctx.ellipse(boy.x, gy + 3, 22 * sh + 6, 5, 0, 0, Math.PI * 2);
  ctx.fill();

  /* радужный шлейф за полный набор достижений */
  if (achMask === (1 << ACHIEVEMENTS.length) - 1) {
    const rc = ['#ff5a5a', '#ffb43c', '#fff05a', '#78e678', '#5aaaff', '#d278ff'];
    for (let i = 0; i < 6; i++) {
      const tx = boy.x - 30 - i * 9;
      const ty = by - 24 + Math.sin(t * 0.1 + i * 0.7) * 8;
      ctx.fillStyle = rc[i];
      ctx.beginPath();
      ctx.arc(tx, ty, 3.2, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  ctx.save();
  ctx.translate(boy.x, by);
  if ((duckHeld || padDown) && boy.onGround) ctx.scale(1.12, 0.58);

  if (boy.invuln > 0 && Math.floor(t / 4) % 2 === 0) ctx.globalAlpha = 0.35;

  const ph = boy.phase * 6;
  const legA = Math.sin(ph);
  const legB = Math.sin(ph + Math.PI);
  const bob = Math.abs(Math.cos(ph)) * 2.5;

  ctx.translate(0, -bob);

  drawLeg(legB, '#22304a');
  drawArm(-legB, '#d79a70');

  ctx.fillStyle = SKINS[skin].robe;
  ctx.beginPath();
  ctx.moveTo(-8, -46);
  ctx.quadraticCurveTo(-12, -30, -7, -18);
  ctx.lineTo(7, -18);
  ctx.quadraticCurveTo(11, -32, 8, -46);
  ctx.closePath();
  ctx.fill();

  ctx.strokeStyle = SKINS[skin].belt;
  ctx.lineWidth = 3;
  ctx.beginPath();
  ctx.moveTo(-8, -26);
  ctx.lineTo(8, -25);
  ctx.stroke();

  ctx.strokeStyle = SKINS[skin].accent;
  ctx.lineWidth = 1.5;
  ctx.beginPath();
  ctx.moveTo(-1, -46);
  ctx.lineTo(0, -19);
  ctx.stroke();

  drawLeg(legA, '#2c3a55');
  drawArm(legA, '#e8a87c');

  drawHead();

  ctx.restore();
}

function drawCoin(c) {
  const gy = groundY();
  const y = gy - c.h;

  ctx.save();
  ctx.translate(c.x, y);

  if (c.bar) {
    ctx.rotate(Math.sin(c.rot) * 0.15);
    const w = 34;
    const h = 17;

    const gl = ctx.createRadialGradient(0, 0, 2, 0, 0, 32);
    gl.addColorStop(0, 'rgba(255,220,90,0.5)');
    gl.addColorStop(1, 'rgba(255,220,90,0)');
    ctx.fillStyle = gl;
    ctx.beginPath();
    ctx.arc(0, 0, 32, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#b8860b';
    rr(-w / 2, -h / 2, w, h, 5);
    ctx.fill();

    ctx.fillStyle = '#f5c518';
    rr(-w / 2 + 2, -h / 2 + 2, w - 4, h - 6, 4);
    ctx.fill();

    ctx.fillStyle = '#fff0a0';
    rr(-w / 2 + 5, -h / 2 + 4, w - 14, 4, 2);
    ctx.fill();

    ctx.fillStyle = '#7a5a08';
    ctx.font = 'bold 9px system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('GOLD', 0, 3);
  } else if (c.gem) {
    /* самоцвет: +10 золота */
    const s = 1 + 0.12 * Math.sin(c.rot * 2);
    ctx.fillStyle = '#78e6ff';
    ctx.beginPath();
    ctx.moveTo(c.x, y - 14 * s);
    ctx.lineTo(c.x + 10 * s, y);
    ctx.lineTo(c.x, y + 14 * s);
    ctx.lineTo(c.x - 10 * s, y);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#dcfaff';
    ctx.beginPath();
    ctx.moveTo(c.x, y - 7 * s);
    ctx.lineTo(c.x + 5 * s, y);
    ctx.lineTo(c.x, y + 7 * s);
    ctx.lineTo(c.x - 5 * s, y);
    ctx.closePath();
    ctx.fill();
  } else {
    const squash = 0.35 + 0.65 * Math.abs(Math.cos(c.rot));

    const gl = ctx.createRadialGradient(0, 0, 1, 0, 0, 28);
    gl.addColorStop(0, 'rgba(255,220,90,0.5)');
    gl.addColorStop(1, 'rgba(255,220,90,0)');
    ctx.fillStyle = gl;
    ctx.beginPath();
    ctx.arc(0, 0, 28, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#c98a12';
    ctx.beginPath();
    ctx.ellipse(0, 0, 11 * squash, 11, 0, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#ffd94a';
    ctx.beginPath();
    ctx.ellipse(0, 0, 8.6 * squash, 8.6, 0, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#fff2b0';
    ctx.beginPath();
    ctx.ellipse(-2.4 * squash, -2.4, Math.max(1, 2.4 * squash), 3, 0, 0, Math.PI * 2);
    ctx.fill();
  }

  ctx.restore();
}

function drawRock(r) {
  const gy = groundY();
  const x = r.x;
  const w = r.w;
  const h = r.h;

  ctx.fillStyle = '#6b5a4a';
  ctx.beginPath();
  ctx.moveTo(x, gy);
  ctx.quadraticCurveTo(x + w * 0.1, gy - h * 0.9, x + w * 0.45, gy - h);
  ctx.quadraticCurveTo(x + w * 0.85, gy - h * 0.95, x + w, gy);
  ctx.closePath();
  ctx.fill();

  ctx.fillStyle = '#8a7460';
  ctx.beginPath();
  ctx.moveTo(x + w * 0.25, gy - h * 0.55);
  ctx.quadraticCurveTo(x + w * 0.45, gy - h * 0.95, x + w * 0.7, gy - h * 0.6);
  ctx.quadraticCurveTo(x + w * 0.5, gy - h * 0.35, x + w * 0.25, gy - h * 0.55);
  ctx.fill();
}

function drawCactus(r) {
  const gy = groundY();
  const cx = r.x + r.w / 2;
  const h = r.h;
  ctx.fillStyle = '#347848';
  ctx.fillRect(cx - 7, gy - h, 14, h);
  ctx.fillStyle = '#54a060';
  ctx.fillRect(cx - 3, gy - h + 5, 5, h - 12);
  ctx.fillStyle = '#347848';
  ctx.fillRect(cx - 18, gy - h * 0.62, 12, 8);
  ctx.fillRect(cx - 18, gy - h * 0.62 - 14, 8, 20);
  ctx.fillRect(cx + 6, gy - h * 0.48, 12, 8);
  ctx.fillRect(cx + 10, gy - h * 0.48 - 10, 8, 16);
  ctx.strokeStyle = '#d2e6aa';
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(cx, gy - h + 6);
  ctx.lineTo(cx - 5, gy - h + 1);
  ctx.stroke();
}

function drawSnake(r) {
  const gy = groundY();
  ctx.strokeStyle = '#54923c';
  ctx.lineWidth = 7;
  ctx.lineCap = 'round';
  ctx.beginPath();
  for (let i = 0; i < 6; i++) {
    const px = r.x + (r.w * i) / 5;
    const py = gy - 6 - Math.sin(i * 1.5 + t * 0.12) * 4;
    if (i === 0) ctx.moveTo(px, py);
    else ctx.lineTo(px, py);
  }
  ctx.stroke();
  ctx.fillStyle = '#68a646';
  ctx.beginPath();
  ctx.arc(r.x + r.w, gy - 8, 6, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#14140a';
  ctx.beginPath();
  ctx.arc(r.x + r.w + 3, gy - 10, 1.6, 0, Math.PI * 2);
  ctx.fill();
}

function drawPit(r) {
  const gy = groundY();
  ctx.fillStyle = '#180c06';
  ctx.beginPath();
  ctx.ellipse(r.x + r.w / 2, gy + 8, r.w / 2, 16, 0, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#080402';
  ctx.beginPath();
  ctx.ellipse(r.x + r.w / 2, gy + 10, r.w / 2 - 5, 11, 0, 0, Math.PI * 2);
  ctx.fill();
  ctx.strokeStyle = '#966c3a';
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.moveTo(r.x + 3, gy + 1);
  ctx.lineTo(r.x + r.w - 3, gy + 1);
  ctx.stroke();
}

function drawRoller(r) {
  const gy = groundY();
  const cx = r.x + r.w / 2;
  const rr = r.w / 2;
  const cy = gy - rr;
  ctx.fillStyle = '#3e3228';
  ctx.beginPath();
  ctx.arc(cx, cy, rr + 2, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#6e5c4a';
  ctx.beginPath();
  ctx.arc(cx, cy, rr, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#8c7660';
  ctx.beginPath();
  ctx.arc(cx - rr * 0.25, cy - rr * 0.3, rr * 0.55, 0, Math.PI * 2);
  ctx.fill();
  const a = r.x * 0.05;
  ctx.strokeStyle = '#4a3c30';
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.moveTo(cx - Math.cos(a) * rr * 0.8, cy - Math.sin(a) * rr * 0.8);
  ctx.lineTo(cx + Math.cos(a) * rr * 0.8, cy + Math.sin(a) * rr * 0.8);
  ctx.stroke();
}

function drawBat(r) {
  const gy = groundY();
  const cx = r.x + r.w / 2;
  const y = gy - r.bottom - 12;
  const flap = Math.sin(t * 0.5) * 8;
  ctx.fillStyle = r.gold ? '#c98a12' : '#2a1c3a';
  /* крылья */
  ctx.beginPath();
  ctx.moveTo(cx, y);
  ctx.quadraticCurveTo(cx - 18, y - 12 - flap, cx - 24, y + 2);
  ctx.quadraticCurveTo(cx - 14, y + 2, cx, y + 4);
  ctx.fill();
  ctx.beginPath();
  ctx.moveTo(cx, y);
  ctx.quadraticCurveTo(cx + 18, y - 12 - flap, cx + 24, y + 2);
  ctx.quadraticCurveTo(cx + 14, y + 2, cx, y + 4);
  ctx.fill();
  /* тело и глаза */
  ctx.beginPath();
  ctx.ellipse(cx, y, 8, 6, 0, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = r.gold ? '#ffd94a' : '#ff6a6a';
  ctx.beginPath();
  ctx.arc(cx - 3, y - 1, 1.5, 0, Math.PI * 2);
  ctx.arc(cx + 3, y - 1, 1.5, 0, Math.PI * 2);
  ctx.fill();
}

function drawStalactite(r) {
  const gy = groundY();
  const tipY = gy - r.bottom;
  const topY = gy - r.h;
  ctx.fillStyle = '#46366e';
  ctx.beginPath();
  ctx.moveTo(r.x, topY);
  ctx.lineTo(r.x + r.w, topY);
  ctx.lineTo(r.x + r.w / 2, tipY);
  ctx.closePath();
  ctx.fill();
  ctx.strokeStyle = '#9682c8';
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.moveTo(r.x + r.w / 2, tipY);
  ctx.lineTo(r.x + r.w * 0.38, topY);
  ctx.stroke();
  ctx.fillStyle = '#c8fff0';
  ctx.beginPath();
  ctx.arc(r.x + r.w / 2, tipY, 3, 0, Math.PI * 2);
  ctx.fill();
}

function drawStalagmite(r) {
  const gy = groundY();
  const topY = gy - r.h;
  ctx.fillStyle = '#46366e';
  ctx.beginPath();
  ctx.moveTo(r.x, gy);
  ctx.lineTo(r.x + r.w, gy);
  ctx.lineTo(r.x + r.w / 2, topY);
  ctx.closePath();
  ctx.fill();
  ctx.strokeStyle = '#9682c8';
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.moveTo(r.x + r.w / 2, topY);
  ctx.lineTo(r.x + r.w * 0.62, gy);
  ctx.stroke();
  ctx.fillStyle = '#c8fff0';
  ctx.beginPath();
  ctx.arc(r.x + r.w / 2, topY, 3, 0, Math.PI * 2);
  ctx.fill();
}

function drawPickup(p) {
  const gy = groundY();
  const y = gy - p.h + Math.sin(t * 0.08 + p.x * 0.02) * 5;
  const pulse = 1 + 0.12 * Math.sin(t * 0.2);
  ctx.strokeStyle = p.type === 0 ? '#ffe680' : p.type === 4 ? '#ffd94a' : '#7de8ff';
  ctx.lineWidth = 2;
  ctx.beginPath();
  ctx.arc(p.x, y, 20 * pulse, 0, Math.PI * 2);
  ctx.stroke();

  ctx.save();
  ctx.translate(p.x, y);
  if (p.type === 0) {
    /* звезда неуязвимости */
    ctx.fillStyle = '#ffe680';
    ctx.beginPath();
    for (let i = 0; i < 10; i++) {
      const a = -Math.PI / 2 + (i * Math.PI) / 5;
      const rad = i % 2 === 0 ? 13 : 5.5;
      if (i === 0) ctx.moveTo(Math.cos(a) * rad, Math.sin(a) * rad);
      else ctx.lineTo(Math.cos(a) * rad, Math.sin(a) * rad);
    }
    ctx.closePath();
    ctx.fill();
  } else if (p.type === 1) {
    /* самоцвет +10 */
    ctx.fillStyle = '#7de8ff';
    ctx.beginPath();
    ctx.moveTo(0, -13);
    ctx.lineTo(10, 0);
    ctx.lineTo(0, 13);
    ctx.lineTo(-10, 0);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#dffaff';
    ctx.beginPath();
    ctx.moveTo(0, -6);
    ctx.lineTo(5, 0);
    ctx.lineTo(0, 6);
    ctx.lineTo(-5, 0);
    ctx.closePath();
    ctx.fill();
  } else if (p.type === 2) {
    /* часы: замедление мира */
    ctx.fillStyle = '#5a96dc';
    ctx.beginPath();
    ctx.arc(0, 0, 12, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#dcf0ff';
    ctx.beginPath();
    ctx.arc(0, 0, 9.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#283c5a';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(0, 0);
    ctx.lineTo(0, -7);
    ctx.moveTo(0, 0);
    ctx.lineTo(5, 2);
    ctx.stroke();
  } else if (p.type === 3) {
    /* сердце: +1 жизнь */
    ctx.fillStyle = '#ff5468';
    ctx.beginPath();
    ctx.arc(-5, -3, 6.5, 0, Math.PI * 2);
    ctx.arc(5, -3, 6.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.moveTo(-11, -1);
    ctx.lineTo(11, -1);
    ctx.lineTo(0, 13);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#ffc8d0';
    ctx.beginPath();
    ctx.arc(-4, -6, 2, 0, Math.PI * 2);
    ctx.fill();
  } else if (p.type === 4) {
    /* золотая жила */
    ctx.fillStyle = '#c98a12';
    ctx.beginPath();
    for (let i = 0; i < 6; i++) {
      const a = Math.PI / 6 + (i * Math.PI) / 3;
      const rad = 14;
      if (i === 0) ctx.moveTo(Math.cos(a) * rad, Math.sin(a) * rad);
      else ctx.lineTo(Math.cos(a) * rad, Math.sin(a) * rad);
    }
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#ffd94a';
    ctx.beginPath();
    for (let i = 0; i < 6; i++) {
      const a = Math.PI / 6 + (i * Math.PI) / 3;
      const rad = 9;
      if (i === 0) ctx.moveTo(Math.cos(a) * rad, Math.sin(a) * rad);
      else ctx.lineTo(Math.cos(a) * rad, Math.sin(a) * rad);
    }
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#fff2b0';
    ctx.beginPath();
    ctx.arc(-2, -3, 3, 0, Math.PI * 2);
    ctx.fill();
  } else {
    /* перо: двойной прыжок */
    ctx.fillStyle = '#e8f4ff';
    ctx.beginPath();
    ctx.ellipse(2, 0, 6, 13, -0.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#9ab8d8';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(-2, 10);
    ctx.lineTo(-2, -10);
    ctx.stroke();
  }
  ctx.restore();
}

function drawChase() {
  if (state !== 'play' || mode !== 2) return;
  const x = boy.x - chaseGap;
  if (x < -80) return;
  const g = ctx.createLinearGradient(0, 0, 0, H);
  g.addColorStop(0, '#24101c');
  g.addColorStop(1, '#4a2010');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, Math.max(0, Math.min(x, W)), H);
  ctx.fillStyle = '#4a2010';
  for (let y = -20; y < H + 20; y += 26) {
    const off = Math.sin(y * 0.05 + t * 0.3) * 8;
    ctx.beginPath();
    ctx.ellipse(x + off, y, 26, 18, 0, 0, Math.PI * 2);
    ctx.fill();
  }
}

function drawPet() {
  if (!petOwned || state !== 'play') return;
  const flap = Math.sin(t * 0.5) * 6;
  const px = petX;
  const py = petY + Math.sin(t * 0.08) * 3;

  /* награда за все достижения: радужные искры */
  if (achMask === (1 << ACHIEVEMENTS.length) - 1) {
    const rc = ['#ff5a5a', '#ffb43c', '#fff05a', '#78e678', '#5aaaff', '#d278ff'];
    for (let i = 0; i < 6; i++) {
      const a = t * 0.05 + (i * Math.PI) / 3;
      ctx.fillStyle = rc[i];
      ctx.beginPath();
      ctx.arc(px + Math.cos(a) * 18, py + Math.sin(a) * 12, 2.2, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  if (petRadiusLvl > 0) {
    const auraCol = ['', '#78c8ff', '#c88cff', '#ffe68c'][petRadiusLvl];
    const ar = 18 + petRadiusLvl * 5 + Math.sin(t * 0.1) * 2;
    ctx.strokeStyle = auraCol;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(px, py, ar, 0, Math.PI * 2);
    ctx.stroke();
  }

  const golden = petGoldTime > 0;
  ctx.fillStyle = golden ? '#ffeb6e' : ['#ffc846', '#96d2ff', '#e68cdc'][petSkin];
  ctx.beginPath();
  ctx.ellipse(px, py, 11, 8, 0, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = golden ? '#fffac8' : ['#ffe68c', '#c8ebff', '#f5c8f0'][petSkin];
  ctx.beginPath();
  ctx.moveTo(px, py);
  ctx.lineTo(px - 14, py - 10 - flap);
  ctx.lineTo(px - 4, py + 4);
  ctx.closePath();
  ctx.fill();

  ctx.fillStyle = '#1e140a';
  ctx.beginPath();
  ctx.arc(px + 5, py - 2, 1.6, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#e67828';
  ctx.beginPath();
  ctx.moveTo(px + 10, py - 1);
  ctx.lineTo(px + 17, py + 1);
  ctx.lineTo(px + 10, py + 4);
  ctx.closePath();
  ctx.fill();

  if (golden) {
    ctx.fillStyle = '#ffffdc';
    for (let i = 0; i < 3; i++) {
      const a = t * 0.2 + (i * Math.PI * 2) / 3;
      ctx.beginPath();
      ctx.arc(px + Math.cos(a) * 16, py + Math.sin(a) * 11, 1.8, 0, Math.PI * 2);
      ctx.fill();
    }
  }
}

function drawAchToast() {
  if (achToast === null || achToastTime <= 0) return;
  const bw = Math.min(440, W - 40);
  const bx = (W - bw) / 2;
  ctx.fillStyle = 'rgba(20,12,38,0.95)';
  ctx.fillRect(bx, 84, bw, 46);
  ctx.strokeStyle = '#ffd94a';
  ctx.lineWidth = 2;
  ctx.strokeRect(bx, 84, bw, 46);
  ctx.textAlign = 'left';
  ctx.fillStyle = '#ffd94a';
  ctx.font = 'bold 16px system-ui, sans-serif';
  ctx.fillText('\u2605 Достижение: ' + ACHIEVEMENTS[achToast].name, bx + 16, 102);
  ctx.fillStyle = '#dcd2eb';
  ctx.font = '13px system-ui, sans-serif';
  ctx.fillText(ACHIEVEMENTS[achToast].desc, bx + 16, 120);
}

function drawBoss() {
  if (!bossActive || state !== 'play') return;
  const gy = groundY();
  const x = boy.x - bossGap;
  if (x < -220) return;
  const r = 95 + 8 * Math.sin(t * 0.03);
  const cy = gy - r;

  ctx.fillStyle = 'rgba(0,0,0,0.35)';
  ctx.beginPath();
  ctx.ellipse(x, gy + 3, r, 12, 0, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#3e3228';
  ctx.beginPath();
  ctx.arc(x, cy, r + 4, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#6e5c4a';
  ctx.beginPath();
  ctx.arc(x, cy, r, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#8c7660';
  ctx.beginPath();
  ctx.arc(x - r * 0.3, cy - r * 0.3, r * 0.55, 0, Math.PI * 2);
  ctx.fill();

  const a = t * 0.04;
  ctx.strokeStyle = '#4a3c30';
  ctx.lineWidth = 3;
  ctx.beginPath();
  ctx.moveTo(x - Math.cos(a) * r * 0.8, cy - Math.sin(a) * r * 0.8);
  ctx.lineTo(x + Math.cos(a) * r * 0.8, cy + Math.sin(a) * r * 0.8);
  ctx.stroke();
}

function drawMissionToast() {
  if (missionToastTime <= 0) return;
  ctx.textAlign = 'center';
  ctx.fillStyle = '#78dc8c';
  ctx.font = 'bold 16px system-ui, sans-serif';
  ctx.fillText(missionToastText, W / 2, 148);
}

function drawWeather(gy) {
  if (state !== 'play') return;
  const bio = currentBiome();
  if (weather === 1) {
    /* звёздный дождь: яркие головы с хвостом */
    for (let i = 0; i < 12; i++) {
      const sx = (i * 137 + t * (2.5 + (i % 3) * 0.8)) % W;
      const sy = (i * 91 + t * (5 + (i % 4) * 1.2)) % gy;
      const br = 0.35 + 0.65 * ((i % 4) / 3);
      ctx.globalAlpha = br;
      ctx.strokeStyle = bio.star;
      ctx.lineWidth = 1 + (i % 3) * 0.6;
      ctx.beginPath();
      ctx.moveTo(sx, sy);
      ctx.lineTo(sx - 14, sy - 9);
      ctx.stroke();
      ctx.fillStyle = bio.star;
      ctx.beginPath();
      ctx.arc(sx, sy, 1.2 + (i % 3) * 0.5, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
  } else if (weather === 2) {
    /* туман */
    ctx.fillStyle = 'rgba(210,218,230,0.22)';
    for (let i = 0; i < 5; i++) {
      const fx = ((i * 263 + t * 0.5) % (W + 420)) - 210;
      ctx.beginPath();
      ctx.ellipse(fx, gy - 20 - i * 10, 220, 22, 0, 0, Math.PI * 2);
      ctx.fill();
    }
  } else if (weather === 3) {
    /* пыль */
    ctx.fillStyle = bio.star;
    for (let i = 0; i < 30; i++) {
      const sx = ((i * 97.3 - t * 8) % W + W) % W;
      const sy = (i * 53.7 + t * 1.5) % gy;
      ctx.beginPath();
      ctx.arc(sx, sy, 1.5, 0, Math.PI * 2);
      ctx.fill();
    }
  } else if (weather === 4) {
    /* снег */
    ctx.fillStyle = 'rgba(255,255,255,0.85)';
    for (let i = 0; i < 40; i++) {
      const sx = ((i * 73.1 - t * (1.5 + (i % 3)) + Math.sin(t * 0.05 + i) * 8) % W + W) % W;
      const sy = (i * 47.3 + t * (2 + (i % 4))) % gy;
      ctx.beginPath();
      ctx.arc(sx, sy, 1.8, 0, Math.PI * 2);
      ctx.fill();
    }
  } else if (weather === 5) {
    /* кристальный блеск */
    ctx.fillStyle = 'rgba(200,255,240,0.9)';
    for (let i = 0; i < 24; i++) {
      const sx = ((i * 113.7 + Math.sin(t * 0.02 + i) * 40) % W + W) % W;
      const sy = (i * 67.1 + t * 0.4) % gy;
      const tw = 0.5 + 0.5 * Math.sin(t * 0.1 + i * 1.7);
      ctx.beginPath();
      ctx.arc(sx, sy, 1 + tw * 2, 0, Math.PI * 2);
      ctx.fill();
    }
  }
}

/* «новое лучшее комбо»: один раз за забег */
/* короткие фанфары к баннеру рекорда */
function fanfare() {
  const notes = [880, 1320, 1760];
  for (let i = 0; i < notes.length; i++) blip(notes[i], 0.08 + i * 0.03, 'triangle');
}

function checkComboRecord() {
  if (!comboRecordPassed && bestComboEver > 0 && combo > bestComboEver) {
    comboRecordPassed = true;
    flash(currentBiome().star, 0.4);
    blip(1480, 0.1, 'triangle');
  }
}

function goldPerMinute() {
  return t > 0 ? Math.round(score * 3600 / t) : 0;
}

function recordGpm() {
  const gpm = goldPerMinute();
  if (gpm > bestGpm) {
    bestGpm = gpm;
    localStorage.setItem('goldRunnerBestGpm', String(bestGpm));
  }
}

function drawHud() {
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';
  ctx.font = 'bold 22px system-ui, sans-serif';
  ctx.fillStyle = '#ffd94a';
  ctx.fillText('Золото: ' + score + (recordPassed ? ' \u2605' : ''), 20, 34);

  ctx.font = '13px system-ui, sans-serif';
  ctx.fillStyle = 'rgba(255,233,184,0.7)';
  ctx.fillText('Темп \u00d7' + (worldSpeed / 6).toFixed(1) + ' · ' + goldPerMinute() + ' зл/мин', 20, 56);

  if (combo >= 2) {
    ctx.fillStyle = '#ffb43c';
    ctx.fillText('Комбо \u00d7' + Math.min(5, 1 + Math.floor(combo / 8)), 20, 74);
  }

  if (mode === 2) {
    ctx.fillStyle = chaseGap < 180 ? '#ff5a50' : '#e6c88c';
    ctx.fillText('Погоня: отрыв ' + Math.floor(chaseGap / 40) + ' м', 20, 92);
  }

  if (bossActive) {
    ctx.fillStyle = '#ff5a50';
    ctx.fillText('БОСС: гигантский валун! ' + Math.max(0, bossTime / 60).toFixed(1) + ' с', 20, 110);
  }

  if (dailyOn && state === 'play') {
    ctx.fillStyle = '#e6d2a0';
    ctx.fillText(
      'Миссии: ' + score + '/' + dailyGoldGoal() + ' · ' + Math.floor(dist / 40) + '/' +
        dailyMetersGoal() + ' м · комбо ' + bestCombo + '/' + dailyComboGoal() + ' · серия ' +
        (dailyRecord().streak || 0),
      20,
      128
    );
  }

  if (weather === 2 && state === 'play') {
    ctx.fillStyle = '#d2dae6';
    ctx.fillText('Туман: награда \u00d72', 20, 146);
  }

  if (timeWarp > 0 && state === 'play') {
    ctx.fillStyle = '#96c8ff';
    ctx.fillText('Замедление ' + (timeWarp / 60).toFixed(1) + ' с', 20, 164);
  }

  if (gemStreak >= 2 && state === 'play') {
    ctx.fillStyle = '#8ce6ff';
    ctx.fillText('Кристальная серия ' + gemStreak + '/5', 20, 182);
  }

  if (magnetTime > 0 && state === 'play') {
    ctx.fillStyle = '#e68c8c';
    ctx.fillText('Магнит ' + (magnetTime / 60).toFixed(1) + ' с', 20, 200);
  }

  if (featherTime > 0 && state === 'play') {
    ctx.fillStyle = '#cfe6ff';
    ctx.fillText('Двойной прыжок ' + (featherTime / 60).toFixed(1) + ' с', 20, 236);
  }

  if (caveCleans > 0 && state === 'play') {
    ctx.fillStyle = '#c8fff0';
    ctx.fillText('Пещера: ' + caveCleans + ' чистых', 20, 218);
  }

  ctx.textAlign = 'right';
  ctx.font = '24px system-ui, sans-serif';
  let hx = W - 20;
  const maxLives = mode === 1 ? 1 : 3;
  for (let i = 0; i < maxLives; i++) {
    ctx.fillStyle = i < lives ? '#ff5468' : 'rgba(255,255,255,0.18)';
    ctx.fillText('\u2665', hx, 34);
    hx -= 28;
  }

  /* баннер активного события */
  if (curEvent >= 0) {
    const ev = EVENTS[curEvent];    const bw = Math.min(420, Math.max(240, W - 400));
    const bx = (W - bw) / 2;
    ctx.textAlign = 'left';
    ctx.fillStyle = 'rgba(16,10,34,0.92)';
    ctx.fillRect(bx, 16, bw, 54);
    ctx.strokeStyle = ev.color;
    ctx.lineWidth = 2;
    ctx.strokeRect(bx, 16, bw, 54);
    ctx.fillStyle = ev.color;
    ctx.font = 'bold 16px system-ui, sans-serif';
    ctx.fillText(ev.name, bx + 14, 32);
    ctx.fillStyle = '#dcd2eb';
    ctx.font = '13px system-ui, sans-serif';
    ctx.fillText(ev.desc, bx + 14, 52);
    ctx.fillStyle = ev.color;
    ctx.fillRect(bx + 14, 60, (bw - 28) * Math.max(0, eventTime / ev.dur), 4);
    ctx.textAlign = 'right';
    ctx.fillStyle = '#dcd2eb';
    ctx.font = '13px system-ui, sans-serif';
    ctx.fillText(Math.ceil(eventTime / 60) + ' с', bx + bw - 14, 32);
    ctx.textAlign = 'left';
  } else if (eventCooldown < 120 && state === 'play') {
    /* предупреждение о скором событии */
    ctx.textAlign = 'center';
    ctx.fillStyle = 'rgba(255,233,184,' + (0.45 + 0.35 * Math.sin(t * 0.3)).toFixed(3) + ')';
    ctx.font = 'bold 15px system-ui, sans-serif';
    ctx.fillText('Скоро событие! ' + Math.ceil(eventCooldown / 60) + ' с', W / 2, 30);
    ctx.textAlign = 'left';
  }
}

function drawOverlay() {
  if (state === 'play') return;

  ctx.fillStyle = 'rgba(10,6,20,0.6)';
  ctx.fillRect(0, 0, W, H);
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  menuRects = [];
  pauseRects = [];

  if (state === 'start') {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 46px system-ui, sans-serif';
    ctx.fillText('Золотая погоня', W / 2, H / 2 - 80);
    if (H > W) {
      ctx.fillStyle = 'rgba(255,233,184,0.75)';
      ctx.font = '14px system-ui, sans-serif';
      ctx.fillText('Поверни телефон: в альбомной ориентации удобнее', W / 2, H / 2 - 210);
    }
    /* живые украшения меню: монеты и питомец */
    for (let i = 0; i < 3; i++) {
      const bob = Math.sin(t * 0.05 + i * 1.7) * 6;
      const cx = W / 2 - 230 + i * 34;
      const cy = H / 2 - 80 + bob;
      const sq = 0.35 + 0.65 * Math.abs(Math.cos(t * 0.04 + i * 1.3));
      ctx.fillStyle = '#c98a12';
      ctx.beginPath();
      ctx.ellipse(cx, cy, 11 * sq, 11, 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#ffd94a';
      ctx.beginPath();
      ctx.ellipse(cx, cy, 8.6 * sq, 8.6, 0, 0, Math.PI * 2);
      ctx.fill();
    }
    if (petOwned) {
      const bx = W / 2 + 200;
      const byy = H / 2 - 80 + Math.sin(t * 0.08) * 6;
      ctx.fillStyle = '#ffc846';
      ctx.beginPath();
      ctx.ellipse(bx, byy, 11, 8, 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#ffe68c';
      ctx.beginPath();
      ctx.moveTo(bx, byy);
      ctx.lineTo(bx - 14, byy - 10 - Math.sin(t * 0.5) * 6);
      ctx.lineTo(bx - 4, byy + 4);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = '#1e140a';
      ctx.beginPath();
      ctx.arc(bx + 5, byy - 2, 1.6, 0, Math.PI * 2);
      ctx.fill();
    }
    /* мерцающие искры по краям */
    for (let i = 0; i < 8; i++) {
      const a = t * 0.01 + i * 0.8;
      const sx = (i % 2 === 0 ? W / 2 - 260 : W / 2 + 260) + Math.sin(a) * 14;
      const sy = H / 2 - 160 + ((i * 71) % 320) + Math.cos(a) * 8;
      const tw = 0.5 + 0.5 * Math.sin(t * 0.08 + i * 1.9);
      ctx.fillStyle = 'rgba(255,233,184,' + (0.25 + 0.6 * tw) + ')';
      ctx.beginPath();
      ctx.arc(sx, sy, 1.2 + tw * 1.6, 0, Math.PI * 2);
      ctx.fill();
    }

    ctx.fillStyle = '#f3e9d2';
    ctx.font = '20px system-ui, sans-serif';
    ctx.fillText('Беги и собирай золото, перепрыгивай камни', W / 2, H / 2 - 20);
    ctx.fillText('Режим: ' + MODE_NAMES[mode] + ' (M) · Скин: ' + SKINS[skin].name + ' (K)' + (dailyOn ? ' · ежедневный: ' + dailyBest() + ' · миссии ' + dailyMissionsDone() + '/3 · серия ' + (dailyRecord().streak || 0) : ' · D ежедневный'), W / 2, H / 2 + 14);
    ctx.fillText('Магазин: B · Достижения: A (' + achCount() + '/' + ACHIEVEMENTS.length + ') · Копилка: ' + wallet + ' · нед. ' + weeklyBest() + ' · рекорд ' + bestGpm + ' зл/мин · комбо ' + bestComboEver, W / 2, H / 2 + 48);

    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 24px system-ui, sans-serif';
    ctx.globalAlpha = 0.6 + 0.4 * Math.sin(t * 0.08);
    ctx.fillText('Нажми Пробел или коснись экрана', W / 2, H / 2 + 90);
    ctx.globalAlpha = 1;

    /* касаемые кнопки меню: на узком экране переносим в два ряда */
    menuRects = [];
    const newN = shopNewCount();
    const labels = ['Магазин' + (newN > 0 ? ' \u2726' + newN : ''), 'Достижения', 'Рекорды', 'Режим', 'Ежедневный', 'Настройки'];
    const perRow = W < 560 ? 3 : labels.length;
    const bw = Math.min(150, (W - 60) / perRow);
    const gap = 8;
    const rowItems = Math.min(perRow, labels.length);
    const total = bw * rowItems + gap * (rowItems - 1);
    const x0 = (W - total) / 2;
    for (let i = 0; i < labels.length; i++) {
      const col = i % perRow;
      const rowI = Math.floor(i / perRow);
      const bx = x0 + col * (bw + gap);
      const by = H / 2 + 120 + rowI * 46;
      const hov = hovered({ x: bx, y: by, w: bw, h: 36 });
      const pressed = hov && pressFlash > 0;
      const oy = pressed ? 2 : 0;
      menuRects.push({ x: bx, y: by, w: bw, h: 36, action: i });
      ctx.fillStyle = pressed ? 'rgba(30,20,48,0.95)' : (hov ? 'rgba(84,62,124,0.95)' : 'rgba(40,28,64,0.9)');
      ctx.fillRect(bx, by + oy, bw, 36);
      if (i === 0 && newN > 0) {
        /* кнопка магазина пульсирует, пока есть новинки */
        const pulse = 0.5 + 0.5 * Math.sin(t * 0.12);
        ctx.strokeStyle = 'rgba(255,233,138,' + (0.45 + 0.55 * pulse).toFixed(3) + ')';
      } else {
        ctx.strokeStyle = hov ? '#ffe98a' : '#ffc83c';
      }
      ctx.lineWidth = 2;
      ctx.strokeRect(bx, by + oy, bw, 36);
      ctx.fillStyle = '#ffd94a';
      ctx.font = 'bold 14px system-ui, sans-serif';
      ctx.fillText(labels[i], bx + bw / 2, by + 18 + oy);
    }
  } else if (state === 'ach') {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    ctx.fillText('Достижения', W / 2, H / 2 - 180);

    ctx.textAlign = 'left';
    const order = ACHIEVEMENTS.map((_, i) => i).sort((a, b) => {
      const ga = (achMask & (1 << a)) !== 0;
      const gb = (achMask & (1 << b)) !== 0;
      if (ga !== gb) return ga ? -1 : 1;
      return a - b;
    });
    const listTop = H / 2 - 130;
    const listBottom = H / 2 + 150;
    const maxScroll = Math.max(0, order.length * 38 - (listBottom - listTop));
    achScroll = Math.min(Math.max(0, achScroll), maxScroll);
    for (let row = 0; row < order.length; row++) {
      const i = order[row];
      const y = listTop + row * 38 - achScroll;
      if (y < listTop - 10 || y > listBottom + 10) continue;
      const got = (achMask & (1 << i)) !== 0;
      ctx.fillStyle = got ? '#78dc8c' : 'rgba(255,255,255,0.35)';
      ctx.font = 'bold 16px system-ui, sans-serif';
      ctx.fillText((got ? '\u2713 ' : '\u00b7 ') + ACHIEVEMENTS[i].name, W / 2 - 220, y);
      ctx.fillStyle = got ? '#dcd2eb' : 'rgba(255,255,255,0.25)';
      ctx.font = '13px system-ui, sans-serif';
      ctx.fillText(ACHIEVEMENTS[i].desc, W / 2 - 40, y);
      if (!got) {
        const pr = achProgress(i);
        const frac = Math.max(0, Math.min(1, pr[0] / pr[1]));
        ctx.fillStyle = 'rgba(255,255,255,0.10)';
        ctx.fillRect(W / 2 - 40, y + 10, 180, 4);
        ctx.fillStyle = 'rgba(180,160,220,0.8)';
        ctx.fillRect(W / 2 - 40, y + 10, 180 * frac, 4);
        ctx.fillStyle = 'rgba(255,255,255,0.4)';
        ctx.font = '12px system-ui, sans-serif';
        ctx.fillText(pr[0] + '/' + pr[1], W / 2 + 150, y + 12);
      }
    }
    ctx.textAlign = 'center';
    achBackRect = { x: W / 2 - 80, y: H / 2 + 180, w: 160, h: 34 };
    ctx.fillStyle = 'rgba(40,28,64,0.9)';
    ctx.fillRect(achBackRect.x, achBackRect.y, achBackRect.w, achBackRect.h);
    ctx.strokeStyle = '#ffc83c';
    ctx.lineWidth = 2;
    ctx.strokeRect(achBackRect.x, achBackRect.y, achBackRect.w, achBackRect.h);
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 15px system-ui, sans-serif';
    ctx.fillText('Назад', W / 2, H / 2 + 197);

    ctx.fillStyle = 'rgba(255,233,184,0.7)';
    ctx.font = '15px system-ui, sans-serif';
    ctx.fillText('\u2191 \u2193 / свайп — прокрутка', W / 2, H / 2 + 235);
  } else if (state === 'records') {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    ctx.fillText('Рекорды', W / 2, H / 2 - 150);

    const rows = recordRows();
    ctx.font = '19px system-ui, sans-serif';
    for (let i = 0; i < rows.length; i++) {
      const y = H / 2 - 92 + i * 34;
      const tier = medalTier(rows[i].value, rows[i].tiers);
      const pop = Math.min(1, recordsAnim / 20);
      const mr = 6 * pop;
      if (mr > 0.2) {
        ctx.fillStyle = MEDAL_COLORS[tier];
        ctx.beginPath();
        ctx.arc(W / 2 - 215, y, mr, 0, Math.PI * 2);
        ctx.fill();
        if (tier === 3) {
          ctx.strokeStyle = 'rgba(255,217,74,' + (0.35 + 0.3 * Math.sin(t * 0.15)).toFixed(3) + ')';
          ctx.lineWidth = 2;
          ctx.beginPath();
          ctx.arc(W / 2 - 215, y, mr + 4, 0, Math.PI * 2);
          ctx.stroke();
        }
      }
      if (tier > 0) {
        ctx.strokeStyle = 'rgba(255,255,255,0.5)';
        ctx.lineWidth = 1;
        ctx.stroke();
      }
      ctx.textAlign = 'left';
      ctx.fillStyle = '#d8c8b0';
      ctx.fillText(rows[i].name, W / 2 - 200, y);
      ctx.textAlign = 'right';
      ctx.fillStyle = '#ffd94a';
      ctx.fillText(rows[i].text, W / 2 + 200, y);
      /* прогресс до следующей медали */
      const frac = medalProgress(rows[i].value, rows[i].tiers);
      ctx.fillStyle = 'rgba(70,56,96,0.8)';
      ctx.fillRect(W / 2 + 60, y + 10, 140, 3);
      if (frac > 0) {
        ctx.fillStyle = MEDAL_COLORS[Math.min(3, tier + 1)];
        ctx.fillRect(W / 2 + 60, y + 10, 140 * frac, 3);
      }
    }
    ctx.textAlign = 'center';
    const nextMedal = nextMedalInfo();
    if (nextMedal) {
      ctx.fillStyle = 'rgba(255,233,184,0.75)';
      ctx.font = '15px system-ui, sans-serif';
      ctx.fillText('Ближайшая медаль: ' + nextMedal.name + ' · ещё ' + nextMedal.gap, W / 2, H / 2 + 108);
    }
    recordsBackRect = { x: W / 2 + 10, y: H / 2 + 130, w: 150, h: 34 };
    recordsResetRect = { x: W / 2 - 160, y: H / 2 + 130, w: 150, h: 34 };
    for (const btn of [
      { r: recordsBackRect, label: 'Назад (R)', ok: true },
      { r: recordsResetRect, label: 'Сбросить (X)', ok: false },
    ]) {
      ctx.fillStyle = 'rgba(40,28,64,0.9)';
      ctx.fillRect(btn.r.x, btn.r.y, btn.r.w, btn.r.h);
      ctx.strokeStyle = btn.ok ? '#ffc83c' : '#ff8a80';
      ctx.lineWidth = 2;
      ctx.strokeRect(btn.r.x, btn.r.y, btn.r.w, btn.r.h);
      ctx.fillStyle = btn.ok ? '#ffd94a' : '#ff8a80';
      ctx.font = 'bold 15px system-ui, sans-serif';
      ctx.fillText(btn.label, btn.r.x + btn.r.w / 2, btn.r.y + btn.r.h / 2);
    }

    if (confirmReset) {
      const dw = 340;
      const dh = 120;
      const dx = (W - dw) / 2;
      const dy = (H - dh) / 2;
      ctx.fillStyle = 'rgba(16,10,34,0.97)';
      ctx.fillRect(dx, dy, dw, dh);
      ctx.strokeStyle = '#ff8a80';
      ctx.lineWidth = 2;
      ctx.strokeRect(dx, dy, dw, dh);
      ctx.fillStyle = '#ff8a80';
      ctx.font = 'bold 18px system-ui, sans-serif';
      ctx.fillText('Сбросить все рекорды?', W / 2, dy + 28);
      ctx.fillStyle = 'rgba(255,233,184,0.7)';
      ctx.font = '14px system-ui, sans-serif';
      ctx.fillText('Это нельзя отменить', W / 2, dy + 54);
      resetYesRect = { x: W / 2 - 125, y: dy + 76, w: 110, h: 30 };
      resetNoRect = { x: W / 2 + 15, y: dy + 76, w: 110, h: 30 };
      for (const cr of [resetYesRect, resetNoRect]) {
        const yes = cr === resetYesRect;
        ctx.fillStyle = 'rgba(40,28,64,0.95)';
        ctx.fillRect(cr.x, cr.y, cr.w, cr.h);
        ctx.strokeStyle = yes ? '#ff8a80' : '#78dc8c';
        ctx.lineWidth = 2;
        ctx.strokeRect(cr.x, cr.y, cr.w, cr.h);
        ctx.fillStyle = yes ? '#ff8a80' : '#78dc8c';
        ctx.font = 'bold 15px system-ui, sans-serif';
        ctx.fillText(yes ? 'Да' : 'Нет', cr.x + cr.w / 2, cr.y + cr.h / 2);
      }
    }
  } else if (state === 'paused') {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    ctx.fillText('Пауза', W / 2, H / 2 - 80);
    ctx.fillStyle = '#f3e9d2';
    ctx.font = '20px system-ui, sans-serif';
    ctx.fillText('Esc / P / тап — продолжить', W / 2, H / 2 - 20);
    ctx.fillStyle = 'rgba(255,233,184,0.9)';
    ctx.font = 'bold 17px system-ui, sans-serif';
    ctx.fillText('Метров: ' + Math.floor(dist / 40) + ' · Золото: ' + score + ' · Комбо: ' + combo + ' · Золото/мин: ' + goldPerMinute(), W / 2, H / 2 + 20);
    ctx.fillStyle = 'rgba(255,233,184,0.7)';
    ctx.font = '16px system-ui, sans-serif';
    ctx.fillText('Q — выйти в меню', W / 2, H / 2 + 54);

    const labels = ['Продолжить', 'В меню', 'Заново', 'Настройки'];
    const perRowP = W < 700 ? 2 : labels.length;
    const bw = Math.min(150, (W - 60) / perRowP);
    const gap = 14;
    const rowItemsP = Math.min(perRowP, labels.length);
    const total = bw * rowItemsP + gap * (rowItemsP - 1);
    const bx0 = (W - total) / 2;
    for (let i = 0; i < labels.length; i++) {
      const col = i % perRowP;
      const rowI = Math.floor(i / perRowP);
      const x = bx0 + col * (bw + gap);
      const by = H / 2 + 100 + rowI * 44;
      const hov = hovered({ x: x, y: by, w: bw, h: 36 });
      const pressed = hov && pressFlash > 0;
      const oy = pressed ? 2 : 0;
      pauseRects.push({ x: x, y: by, w: bw, h: 36, action: i });
      ctx.fillStyle = pressed ? 'rgba(30,20,48,0.95)' : (hov ? 'rgba(84,62,124,0.95)' : 'rgba(40,28,64,0.9)');
      ctx.fillRect(x, by + oy, bw, 36);
      ctx.strokeStyle = hov ? '#ffe98a' : '#ffc83c';
      ctx.lineWidth = 2;
      ctx.strokeRect(x, by + oy, bw, 36);
      ctx.fillStyle = '#ffd94a';
      ctx.font = 'bold 15px system-ui, sans-serif';
      ctx.fillText(labels[i], x + bw / 2, by + 18 + oy);
    }
  } else if (state === 'settings') {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    ctx.fillText('Настройки', W / 2, H / 2 - 120);

    ctx.fillStyle = '#f3e9d2';
    ctx.font = '20px system-ui, sans-serif';
    ctx.fillText('Громкость: ' + Math.round(masterVolume * 100) + '%' + (muted ? ' (без звука)' : ''), W / 2, H / 2 - 60);

    const sw = Math.min(420, W - 120);
    const sx = (W - sw) / 2;
    const sy = H / 2 - 20;
    settingsSlider = { x: sx, y: sy - 12, w: sw, h: 24 };
    ctx.fillStyle = 'rgba(70,55,90,0.9)';
    ctx.fillRect(sx, sy - 6, sw, 12);
    ctx.fillStyle = '#ffd94a';
    ctx.fillRect(sx, sy - 6, sw * effectiveVolume(), 12);
    ctx.strokeStyle = 'rgba(255,200,60,0.5)';
    ctx.lineWidth = 1;
    for (let i = 0; i <= 10; i++) {
      const tx = sx + sw * i / 10;
      ctx.beginPath();
      ctx.moveTo(tx, sy + 9);
      ctx.lineTo(tx, sy + 13);
      ctx.stroke();
    }
    ctx.fillStyle = '#ffe9b0';
    ctx.beginPath();
    ctx.arc(sx + sw * effectiveVolume(), sy, 11, 0, Math.PI * 2);
    ctx.fill();

    const bw = 170;
    const gap = 16;
    settingsMute = { x: W / 2 - bw - gap / 2, y: H / 2 + 50, w: bw, h: 40 };
    settingsBack = { x: W / 2 + gap / 2, y: H / 2 + 50, w: bw, h: 40 };
    const btns = [
      { r: settingsMute, label: muted ? 'Включить звук' : 'Без звука' },
      { r: settingsBack, label: 'Назад' },
    ];
    for (const b of btns) {
      const hov = hovered(b.r);
      const pressed = hov && pressFlash > 0;
      const oy = pressed ? 2 : 0;
      ctx.fillStyle = pressed ? 'rgba(30,20,48,0.95)' : (hov ? 'rgba(84,62,124,0.95)' : 'rgba(40,28,64,0.9)');
      ctx.fillRect(b.r.x, b.r.y + oy, b.r.w, b.r.h);
      ctx.strokeStyle = hov ? '#ffe98a' : '#ffc83c';
      ctx.lineWidth = 2;
      ctx.strokeRect(b.r.x, b.r.y + oy, b.r.w, b.r.h);
      ctx.fillStyle = '#ffd94a';
      ctx.font = 'bold 16px system-ui, sans-serif';
      ctx.fillText(b.label, b.r.x + b.r.w / 2, b.r.y + b.r.h / 2 + oy);
    }

    ctx.fillStyle = 'rgba(255,233,184,0.7)';
    ctx.font = '15px system-ui, sans-serif';
    ctx.fillText('← → громкость · M без звука · Esc назад', W / 2, H / 2 + 130);
  } else if (state === 'shop') {
    shopRects = [];
    shopTabRects = [];
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    const shopNewN = shopNewCount();
    ctx.fillText('Магазин' + (shopNewN > 0 ? ' \u2726' + shopNewN : ''), W / 2, H / 2 - 150);

    /* вкладки */
    const tabNames = ['Предметы', 'Питомец'];
    const tabW = 150;
    const tabGap = 10;
    const tabX0 = (W - (tabW * tabNames.length + tabGap * (tabNames.length - 1))) / 2;
    const tabY = H / 2 - 116;
    for (let i = 0; i < tabNames.length; i++) {
      const tx2 = tabX0 + i * (tabW + tabGap);
      shopTabRects.push({ x: tx2, y: tabY, w: tabW, h: 28, tab: i });
      const cur = i === shopTab;
      const tabNew = shopNewCountTab(i);
      ctx.fillStyle = cur ? 'rgba(80,60,120,0.9)' : 'rgba(24,16,42,0.9)';
      ctx.fillRect(tx2, tabY, tabW, 28);
      ctx.strokeStyle = cur ? '#ffd94a' : '#463860';
      ctx.lineWidth = 2;
      ctx.strokeRect(tx2, tabY, tabW, 28);
      ctx.fillStyle = cur ? '#ffd94a' : 'rgba(150,135,175,0.9)';
      ctx.font = 'bold 15px system-ui, sans-serif';
      ctx.fillText(tabNames[i] + (tabNew > 0 ? ' \u2726' + tabNew : ''), tx2 + tabW / 2, tabY + 14);
    }

    ctx.fillStyle = '#f3e9d2';
    ctx.font = '20px system-ui, sans-serif';
    const affordSum = affordableTotal();
    ctx.fillText('Копилка: ' + wallet + ' золота' + (affordSum > 0 ? ' · доступно на ' + affordSum + ' золота' : ''), W / 2, H / 2 - 84);

    const shopList = shopListIndices();
    const rowW = Math.min(520, W - 40);
    const rowX = (W - rowW) / 2;
    for (let row = 0; row < shopList.length; row++) {
      const i = shopList[row];
      const y = H / 2 - 50 + row * 40;
      shopRects.push({ x: rowX, y: y - 18, w: rowW, h: 38, index: i });
      const it = SHOP_ITEMS[i];
      const hov = hovered(shopRects[shopRects.length - 1]);
      ctx.fillStyle = i === shopSel ? 'rgba(80,60,120,0.85)' : (hov ? 'rgba(64,48,96,0.9)' : 'rgba(40,28,64,0.85)');
      ctx.fillRect(rowX, y - 18, rowW, 38);
      ctx.strokeStyle = i === shopSel ? '#ffd94a' : (hov ? '#9a7fd0' : '#463860');
      ctx.lineWidth = 2;
      ctx.strokeRect(rowX, y - 18, rowW, 38);

      ctx.textAlign = 'left';
      ctx.fillStyle = '#f3e9d2';
      ctx.font = 'bold 17px system-ui, sans-serif';
      let leftText;
      if (i === 3) leftText = it.name + (petOwned ? '  (куплен)' : '');
      else if (i === 4) leftText = it.name + '  ур.' + petRadiusLvl + '/3';
      else if (i === 5) leftText = it.name + '  цвет ' + (petSkin + 1) + '/3';
      else leftText = it.name + '  \u00d7' + stock[i];
      if (isShopNew(i)) leftText += '  \u2726';
      ctx.fillText(leftText, rowX + 16, y);

      ctx.textAlign = 'right';
      const owned = i === 3 && petOwned;
      let rightText = owned ? 'куплен' : it.price + ' золота';
      let rightColor = owned ? '#78dc8c' : wallet >= it.price ? '#ffd94a' : '#8c7068';
      if (i === 4) {
        if (!petOwned) {
          rightText = 'нужен питомец';
          rightColor = '#8c7068';
        } else if (petRadiusLvl >= 3) {
          rightText = 'макс';
          rightColor = '#78dc8c';
        }
      }
      if (i === 5) {
        if (!petOwned) {
          rightText = 'нужен питомец';
          rightColor = '#8c7068';
        } else if (petSkin >= 2) {
          rightText = 'макс';
          rightColor = '#78dc8c';
        }
      }
      const canBuy = canBuyItem(i);
      ctx.fillStyle = rightColor;
      ctx.fillText(rightText, rowX + rowW - 16, y);
      if (canBuy) {
        ctx.fillStyle = '#78dc8c';
        ctx.beginPath();
        ctx.arc(rowX + 10, y, 4, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.textAlign = 'center';
    }

    ctx.fillStyle = 'rgba(255,233,184,0.7)';
    ctx.font = '15px system-ui, sans-serif';
    shopBackRect = { x: W / 2 + 10, y: H / 2 + 190, w: 150, h: 34 };
    ctx.fillStyle = 'rgba(40,28,64,0.9)';
    ctx.fillRect(shopBackRect.x, shopBackRect.y, shopBackRect.w, shopBackRect.h);
    ctx.strokeStyle = '#ffc83c';
    ctx.lineWidth = 2;
    ctx.strokeRect(shopBackRect.x, shopBackRect.y, shopBackRect.w, shopBackRect.h);
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 15px system-ui, sans-serif';
    ctx.fillText('Назад', shopBackRect.x + shopBackRect.w / 2, H / 2 + 207);

    shopBuyAllRect = { x: W / 2 - 160, y: H / 2 + 190, w: 150, h: 34 };
    ctx.fillStyle = 'rgba(40,28,64,0.9)';
    ctx.fillRect(shopBuyAllRect.x, shopBuyAllRect.y, shopBuyAllRect.w, shopBuyAllRect.h);
    ctx.strokeStyle = '#78dc8c';
    ctx.strokeRect(shopBuyAllRect.x, shopBuyAllRect.y, shopBuyAllRect.w, shopBuyAllRect.h);
    ctx.fillStyle = '#78dc8c';
    ctx.fillText('Купить всё (K)', shopBuyAllRect.x + shopBuyAllRect.w / 2, H / 2 + 207);

    ctx.fillStyle = 'rgba(255,233,184,0.7)';
    ctx.font = '15px system-ui, sans-serif';
    ctx.fillText('\u2191 \u2193 / свайп выбрать · \u2190 \u2192 вкладка · Enter / тап купить · \u2726 новое', W / 2, H / 2 + 245);

    if (purchaseLog.length) {
      const lastLog = purchaseLog.slice(-2).map((p) => p.name + ' \u2212' + p.price).join(' · ');
      ctx.fillStyle = 'rgba(255,233,184,0.6)';
      ctx.font = '13px system-ui, sans-serif';
      ctx.fillText('Куплено: ' + lastLog, W / 2, H / 2 + 265);
    }

    /* золотые искры от покупки */
    for (const p of shopParts) {
      ctx.globalAlpha = Math.max(0, p.life);
      ctx.fillStyle = p.c;
      ctx.beginPath();
      ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1;

    /* всплывающая цена «−N» */
    for (const fl of floatLabels) {
      ctx.globalAlpha = Math.max(0, fl.life);
      ctx.fillStyle = '#ffd94a';
      ctx.font = 'bold 18px system-ui, sans-serif';
      ctx.fillText(fl.text, fl.x, fl.y);
    }
    ctx.globalAlpha = 1;

    /* подтверждение дорогой покупки */
    if (confirmBuy !== null) {
      confirmRects = [];
      const it2 = confirmBuy === 'all' ? null : SHOP_ITEMS[confirmBuy];
      const dw = 360;
      const dh = 130;
      const dx = (W - dw) / 2;
      const dy = (H - dh) / 2;
      ctx.fillStyle = 'rgba(16,10,34,0.96)';
      ctx.fillRect(dx, dy, dw, dh);
      ctx.strokeStyle = '#ffc83c';
      ctx.lineWidth = 2;
      ctx.strokeRect(dx, dy, dw, dh);
      ctx.fillStyle = '#ffd94a';
      ctx.font = 'bold 18px system-ui, sans-serif';
      ctx.fillText(confirmBuy === 'all' ? 'Купить всё доступное?' : 'Купить «' + it2.name + '»?', W / 2, dy + 30);
      ctx.fillStyle = '#f3e9d2';
      ctx.font = '18px system-ui, sans-serif';
      ctx.fillText('Цена: ' + (confirmBuy === 'all' ? affordableTotal() : it2.price) + ' золота', W / 2, dy + 58);
      const yes = { x: W / 2 - 130, y: dy + 84, w: 120, h: 32, yes: true };
      const no = { x: W / 2 + 10, y: dy + 84, w: 120, h: 32, yes: false };
      confirmRects.push(yes, no);
      for (const cr of confirmRects) {
        ctx.fillStyle = 'rgba(40,28,64,0.95)';
        ctx.fillRect(cr.x, cr.y, cr.w, cr.h);
        ctx.strokeStyle = cr.yes ? '#78dc8c' : '#ff8a80';
        ctx.lineWidth = 2;
        ctx.strokeRect(cr.x, cr.y, cr.w, cr.h);
        ctx.fillStyle = cr.yes ? '#78dc8c' : '#ff8a80';
        ctx.font = 'bold 16px system-ui, sans-serif';
        ctx.fillText(cr.yes ? 'Да' : 'Нет', cr.x + cr.w / 2, cr.y + cr.h / 2);
      }
    } else {
      confirmRects = [];
    }
  } else {
    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 42px system-ui, sans-serif';
    ctx.fillText('Погоня окончена!', W / 2, H / 2 - 90);

    ctx.fillStyle = '#f3e9d2';
    ctx.font = '26px system-ui, sans-serif';
    ctx.fillText('Собрано золота: ' + score, W / 2, H / 2 - 46);

    ctx.font = '20px system-ui, sans-serif';
    ctx.fillStyle = bestNew ? '#ffd94a' : '#f3e9d2';
    ctx.fillText((bestNew ? '\u2605 Новый рекорд: ' : 'Рекорд: ') + best, W / 2, H / 2 - 14);

    /* мини-график золота за забег */
    const cw = Math.min(360, W - 120);
    const chh = 46;
    const cx0 = (W - cw) / 2;
    const cy0 = H / 2 + 6;
    ctx.fillStyle = 'rgba(20,12,34,0.85)';
    ctx.fillRect(cx0, cy0, cw, chh);
    ctx.strokeStyle = 'rgba(90,72,120,0.9)';
    ctx.lineWidth = 1;
    ctx.strokeRect(cx0, cy0, cw, chh);
    if (runSamples.length >= 2) {
      const secs = Math.max(1, runSamples.length - 1);
      const recordPace = Math.round(bestGpm * secs / 60);
      const maxV = Math.max(1, runSamples[runSamples.length - 1], recordPace);
      ctx.strokeStyle = '#ffd94a';
      ctx.lineWidth = 2;
      ctx.beginPath();
      for (let i = 0; i < runSamples.length; i++) {
        const xx = cx0 + 4 + (cw - 8) * i / (runSamples.length - 1);
        const yy = cy0 + chh - 4 - (chh - 8) * Math.min(1, runSamples[i] / maxV);
        if (i === 0) ctx.moveTo(xx, yy);
        else ctx.lineTo(xx, yy);
      }
      ctx.stroke();
      if (bestGpm > 0) {
        /* пунктир рекордного темпа */
        const recPace = bestGpm * secs / 60;
        const yRec = cy0 + chh - 4 - (chh - 8) * Math.min(1, recPace / maxV);
        ctx.setLineDash([4, 4]);
        ctx.strokeStyle = 'rgba(255,200,60,0.55)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(cx0 + 2, yRec);
        ctx.lineTo(cx0 + cw - 2, yRec);
        ctx.stroke();
        ctx.setLineDash([]);
      }
    } else {
      ctx.fillStyle = 'rgba(140,128,160,0.8)';
      ctx.font = '12px system-ui, sans-serif';
      ctx.fillText('график появится после забега', W / 2, cy0 + chh / 2);
    }

    ctx.font = '18px system-ui, sans-serif';
    ctx.fillStyle = '#d8c8b0';
    ctx.fillText('В копилке: ' + wallet + ' золота · неделя: ' + weeklyBest() + (weekNew ? ' (+50)' : '') + ' · рекорд ' + bestGpm + ' зл/мин', W / 2, H / 2 + 72);

    ctx.fillStyle = '#ffd94a';
    ctx.font = 'bold 22px system-ui, sans-serif';
    ctx.fillText('Пробел или коснись экрана — ещё раз', W / 2, H / 2 + 104);
  }
}

function drawRecordToast() {
  if (recordToast <= 0) return;
  ctx.globalAlpha = Math.min(1, recordToast / 30);
  ctx.fillStyle = 'rgba(20,12,34,0.92)';
  ctx.fillRect(W / 2 - 140, 66, 280, 40);
  ctx.strokeStyle = '#ffd94a';
  ctx.lineWidth = 2;
  ctx.strokeRect(W / 2 - 140, 66, 280, 40);
  ctx.fillStyle = '#ffd94a';
  ctx.font = 'bold 18px system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.fillText('\u2605 Новый рекорд!', W / 2, 86);
  ctx.textAlign = 'left';
  ctx.globalAlpha = 1;
}

function draw() {
  const gy = groundY();
  const bio = currentBiome();
  ctx.save();
  if (shake > 0) ctx.translate(Math.sin(t * 2.7) * shake, Math.cos(t * 3.1) * shake * 0.7);

  const skyKey = bio.name + '|' + W + '|' + H;
  if (skyCache.key !== skyKey) {
    const sky = ctx.createLinearGradient(0, 0, 0, gy);
    sky.addColorStop(0, bio.sky[0]);
    sky.addColorStop(0.55, bio.sky[1]);
    sky.addColorStop(1, bio.sky[2]);
    skyCache = { key: skyKey, grad: sky };
  }
  ctx.fillStyle = skyCache.grad;
  ctx.fillRect(0, 0, W, gy);

  for (const s of stars) {
    const tw = 0.5 + 0.5 * Math.sin(t * 0.05 + s.p);
    ctx.globalAlpha = 0.35 + 0.65 * tw;
    ctx.fillStyle = bio.star;
    ctx.beginPath();
    ctx.arc(s.x * W, s.y * gy, s.r, 0, Math.PI * 2);
    ctx.fill();
  }
  ctx.globalAlpha = 1;

  const mx = W * 0.82;
  const my = gy * 0.22;
  const mr = Math.min(W, H) * 0.06;

  const glow = ctx.createRadialGradient(mx, my, mr * 0.4, mx, my, mr * 2.6);
  glow.addColorStop(0, 'rgba(255,230,150,0.35)');
  glow.addColorStop(1, 'rgba(255,230,150,0)');
  ctx.fillStyle = glow;
  ctx.beginPath();
  ctx.arc(mx, my, mr * 2.6, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#ffe9b0';
  ctx.beginPath();
  ctx.arc(mx, my, mr, 0, Math.PI * 2);
  ctx.fill();

  drawDunes(gy);

  const groundKey = bio.name + '|' + W + '|' + H;
  if (groundCache.key !== groundKey) {
    const gg = ctx.createLinearGradient(0, gy, 0, H);
    gg.addColorStop(0, bio.ground[0]);
    gg.addColorStop(1, bio.ground[1]);
    groundCache = { key: groundKey, grad: gg };
  }
  ctx.fillStyle = groundCache.grad;
  ctx.fillRect(0, gy, W, H - gy);

  /* разметка бегущей земли */
  ctx.strokeStyle = 'rgba(255,210,90,0.18)';
  ctx.lineWidth = 3;
  for (let x = -groundOffset; x < W; x += 40) {
    ctx.beginPath();
    ctx.moveTo(x, gy + 16);
    ctx.lineTo(x + 18, gy + 16);
    ctx.stroke();
  }
  ctx.fillStyle = 'rgba(255,210,90,0.22)';
  for (let i = 0; i < 40; i++) {
    const sx = ((i * 97.3 - groundOffset * 2) % W + W) % W;
    const sy = gy + 8 + ((i * 53.7) % Math.max(10, H - gy - 12));
    ctx.fillRect(sx, sy, 2, 2);
  }

  drawChase();
  drawBoss();

  for (const c of coins) drawCoin(c);
  for (const r of rocks) {
    if (r.type === 1) drawCactus(r);
    else if (r.type === 2) drawSnake(r);
    else if (r.type === 3) drawPit(r);
    else if (r.type === 4) drawRoller(r);
    else if (r.type === 5) drawStalactite(r);
    else if (r.type === 6) drawStalagmite(r);
    else if (r.type === 7) drawBat(r);
    else drawRock(r);
  }

  /* красный «!» за 3 секунды до появления катящегося валуна */
  if (boulderWarn > 0) {
    const frac = Math.max(0, Math.min(1, boulderWarn / 180));
    const wx = W - 54;
    const wy = gy - 56;
    ctx.save();
    ctx.globalAlpha = 0.55 + 0.45 * Math.sin(t * 0.5);
    ctx.fillStyle = 'rgba(255,59,48,0.16)';
    ctx.beginPath();
    ctx.arc(wx, wy, 32, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#ff3b30';
    ctx.lineWidth = 4;
    ctx.beginPath();
    ctx.arc(wx, wy, 32, -Math.PI / 2, -Math.PI / 2 + (1 - frac) * Math.PI * 2);
    ctx.stroke();
    ctx.globalAlpha = 0.7 + 0.3 * Math.sin(t * 0.9);
    ctx.fillStyle = '#ff3b30';
    ctx.font = 'bold 44px system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('!', wx, wy + 2);
    ctx.restore();
  }

  for (const p of pickups) drawPickup(p);

  /* золотые метеоры с огненным следом */
  for (const m of meteors) {
    const mgy = groundY();
    /* тень на земле и предупреждение при падении */
    ctx.fillStyle = 'rgba(10,5,5,0.3)';
    ctx.beginPath();
    ctx.ellipse(m.x, mgy - 3, 12 + Math.min(22, Math.max(0, m.y) * 0.03), 4, 0, 0, Math.PI * 2);
    ctx.fill();
    if (m.y > mgy - 220 && m.y > 0) {
      ctx.fillStyle = 'rgba(255,90,80,' + (0.5 + 0.5 * Math.sin(t * 0.4)).toFixed(3) + ')';
      ctx.font = 'bold 18px system-ui, sans-serif';
      ctx.textAlign = 'center';
      ctx.fillText('!', m.x, Math.max(40, m.y - 28));
      ctx.textAlign = 'left';
    }
    ctx.strokeStyle = 'rgba(255,180,60,0.5)';
    ctx.lineWidth = 4;
    ctx.beginPath();
    ctx.moveTo(m.x + 18, m.y - 18);
    ctx.lineTo(m.x, m.y);
    ctx.stroke();
    ctx.fillStyle = '#ffb43c';
    ctx.beginPath();
    ctx.arc(m.x, m.y, 11, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#ffd94a';
    ctx.beginPath();
    ctx.arc(m.x - 1, m.y - 1, 7, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#fff2b0';
    ctx.beginPath();
    ctx.arc(m.x - 2, m.y - 2, 3.5, 0, Math.PI * 2);
    ctx.fill();
  }

  for (const d of drops) {
    const icy = currentBiome().name === 'Ледяная ночь';
    ctx.fillStyle = icy ? '#dcf5ff' : '#8ce6ff';
    ctx.beginPath();
    ctx.ellipse(d.x, d.y, 3, 6, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = icy ? '#ffffff' : '#c8fff0';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(d.x, d.y - 8);
    ctx.lineTo(d.x, d.y - 2);
    ctx.stroke();
  }

  drawBoySide();
  drawPet();

  for (const p of parts) {
    ctx.globalAlpha = Math.max(0, p.life);
    ctx.fillStyle = p.c;
    ctx.beginPath();
    ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
    ctx.fill();
  }
  ctx.globalAlpha = 1;

  drawWeather(gy);

  ctx.restore();
  if (hurtFlash > 0) {
    ctx.globalAlpha = Math.min(0.35, hurtFlash * 0.5);
    ctx.fillStyle = flashColor;
    ctx.fillRect(0, 0, W, H);
    ctx.globalAlpha = 1;
  }
  drawHud();
  drawOverlay();
  drawAchToast();
  drawMissionToast();
  drawRecordToast();
  drawConfetti();
}

/* ---------- главный цикл ---------- */

/* вибрация геймпада (если браузер и устройство поддерживают) */
function padRumble(strength, ms) {
  const pads = navigator.getGamepads ? navigator.getGamepads() : null;
  const gp = pads && pads[0];
  if (!gp || !gp.vibrationActuator || !gp.vibrationActuator.playEffect) return;
  try {
    gp.vibrationActuator.playEffect('dual-rumble', {
      duration: ms,
      strongMagnitude: strength,
      weakMagnitude: strength,
    });
  } catch (e) {
    /* вибрация необязательна */
  }
}

/* геймпад через Gamepad API */
function pollGamepad() {
  const pads = navigator.getGamepads ? navigator.getGamepads() : null;
  const gp = pads && pads[0];
  if (!gp) {
    padDown = false;
    return;
  }
  const pressed = (i) => !!(gp.buttons[i] && gp.buttons[i].pressed);
  const edge = (i) => pressed(i) && !padPrev[i];
  padDown = pressed(13) || (gp.axes[1] || 0) < -0.5;

  if (edge(0) || edge(9)) {
    if (state === 'play') jump();
    else if (state === 'shop') buyWithFx(shopSel);
    else reset();
  }
  if (edge(1) && state === 'shop') state = 'start';

  for (let i = 0; i < gp.buttons.length; i++) padPrev[i] = pressed(i);
}

function loop(now) {
  let dt = (now - last) / 16.667;
  last = now;
  dt = Math.min(Math.max(dt, 0), 3);

  pollGamepad();
  /* фиксированный шаг симуляции: одинаково на 30, 60 и 144 Гц */
  acc += dt;
  let steps = 0;
  while (acc >= 1 && steps < 3) {
    update(1);
    acc -= 1;
    steps++;
  }
  if (steps === 3) acc = 0; /* не копим долг после лага */
  checkDailyMissions();
  checkShopNews();
  draw();
  musicTick();
  updateMusicDuck();

  requestAnimationFrame(loop);
}

window.addEventListener('resize', resize);
initStars();
resize();
last = performance.now();
requestAnimationFrame(loop);
