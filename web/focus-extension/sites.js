// The site groups and the settings model, shared by the background script and
// the options page, so the two can never disagree about what "News" covers or
// which list a side uses. Loaded after browser.js, which supplies `api`.
//
// Every entry is a bare domain, matched as declarativeNetRequest's
// requestDomains does: "bbc.co.uk" also covers "www.bbc.co.uk" and
// "sport.bbc.co.uk". So a group lists the narrowest domain that does the job -
// "docs.google.com" rather than "google.com", which would also let News and
// Gemini through in allow mode.
//
// `use` says which mode a group is usually chosen in, and only orders the
// list: any group can be allowed or blocked. `except` names subdomains a block
// must never catch, because they are work, or a sign-in step, wearing a
// distracting site's domain.
//
// The first six sites of each group are the ones its card shows as logos
// (logos.js), so each list leads with the names people know it by. The short
// link domains (youtu.be, redd.it, wa.me...) are there because a link in an
// email or a chat arrives on them rather than on the site itself.
//
// Reviewed 31 December 2026: Threads moved to threads.com and Max went back to
// HBO Max at hbomax.com (both 2025); Microsoft 365 is moving its apps to
// cloud.microsoft; Skype and Pocket have closed and are not listed.

const SITE_GROUPS = [
  // Usually blocked.
  { id: 'social', name: 'Social', use: 'block', sites: [
    'facebook.com', 'instagram.com', 'x.com', 'tiktok.com', 'reddit.com',
    'snapchat.com', 'threads.com', 'threads.net', 'bsky.app', 'linkedin.com',
    'pinterest.com', 'tumblr.com', 'quora.com', '9gag.com', 'imgur.com',
    'mastodon.social', 'nextdoor.com', 'bereal.com', 'vk.com', 'lemmy.world',
    'truthsocial.com', 'twitter.com', 'fb.com', 'fb.watch', 'instagr.am',
    'redd.it', 'pin.it'] },
  { id: 'news', name: 'News', use: 'block', sites: [
    'bbc.co.uk', 'theguardian.com', 'nytimes.com', 'cnn.com', 'news.google.com',
    'news.ycombinator.com', 'bbc.com', 'msn.com', 'news.google.co.uk',
    'washingtonpost.com', 'dailymail.co.uk', 'independent.co.uk',
    'telegraph.co.uk', 'thetimes.co.uk', 'thetimes.com', 'news.sky.com',
    'standard.co.uk', 'inews.co.uk', 'express.co.uk', 'metro.co.uk',
    'thesun.co.uk', 'mirror.co.uk', 'gbnews.com', 'newsnow.co.uk',
    'reuters.com', 'apnews.com', 'foxnews.com', 'nbcnews.com', 'cbsnews.com',
    'abcnews.go.com', 'usatoday.com', 'wsj.com', 'latimes.com', 'huffpost.com',
    'news.yahoo.com', 'ft.com', 'economist.com', 'bloomberg.com', 'cnbc.com',
    'axios.com', 'politico.com', 'theatlantic.com', 'newyorker.com', 'vox.com',
    'businessinsider.com', 'buzzfeed.com', 'aljazeera.com', 'npr.org',
    'abc.net.au', 'cbc.ca', 'theverge.com', 'wired.com', 'arstechnica.com',
    'techcrunch.com', 'engadget.com', 'substack.com', 'theonion.com'] },
  { id: 'video', name: 'Video and streaming', use: 'block',
    sites: [
      'youtube.com', 'netflix.com', 'twitch.tv', 'disneyplus.com',
      'primevideo.com', 'hbomax.com', 'youtu.be', 'max.com', 'hulu.com',
      'paramountplus.com', 'peacocktv.com', 'tv.apple.com', 'vimeo.com',
      'dailymotion.com', 'crunchyroll.com', 'nowtv.com', 'channel4.com',
      'itv.com', 'kick.com', 'rumble.com', 'pluto.tv', 'tubitv.com', 'plex.tv'],
    // Google's sign-in passes through accounts.youtube.com to set its
    // cookie, so blocking YouTube must not stop a sign-in to Docs.
    except: ['accounts.youtube.com'] },
  { id: 'shopping', name: 'Shopping', use: 'block',
    sites: [
      'amazon.co.uk', 'ebay.co.uk', 'etsy.com', 'aliexpress.com', 'vinted.co.uk',
      'ikea.com', 'amazon.com', 'ebay.com', 'temu.com', 'shein.com',
      'vinted.com', 'asos.com', 'argos.co.uk', 'johnlewis.com', 'next.co.uk',
      'currys.co.uk', 'very.co.uk', 'ao.com', 'zalando.co.uk', 'depop.com',
      'gumtree.com', 'hotukdeals.com', 'walmart.com', 'target.com',
      'bestbuy.com', 'wayfair.com', 'wayfair.co.uk', 'craigslist.org',
      'slickdeals.net', 'wish.com', 'amzn.to', 'amzn.eu', 'a.co'],
    // The AWS console lives under amazon.com.
    except: ['aws.amazon.com'] },
  { id: 'games', name: 'Games', use: 'block', sites: [
    'steampowered.com', 'roblox.com', 'epicgames.com', 'chess.com',
    'lichess.org', 'itch.io', 'steamcommunity.com', 'poki.com',
    'crazygames.com', 'miniclip.com', 'coolmathgames.com', 'kongregate.com',
    'armorgames.com', 'y8.com', 'geoguessr.com', 'neal.fun', 'agar.io',
    'slither.io', 'ign.com', 'gamespot.com', 'polygon.com', 'kotaku.com',
    'pcgamer.com', 'eurogamer.net', 'rockpapershotgun.com', 'gog.com',
    'xbox.com', 'playstation.com', 'nintendo.com', 'minecraft.net'] },
  { id: 'sport', name: 'Sport', use: 'block', sites: [
    'premierleague.com', 'nba.com', 'espn.com', 'skysports.com',
    'theathletic.com', 'goal.com', 'bleacherreport.com',
    'flashscore.com', 'flashscore.co.uk', 'livescore.com', 'sofascore.com',
    'fotmob.com', 'transfermarkt.com', 'transfermarkt.co.uk', 'talksport.com',
    'espncricinfo.com', 'cricbuzz.com', 'formula1.com', 'autosport.com',
    'uefa.com', 'fifa.com', 'rugbypass.com', 'ufc.com', 'nfl.com', 'mlb.com',
    'nhl.com', 'cbssports.com', 'sports.yahoo.com', 'si.com'] },
  { id: 'gambling', name: 'Betting and gambling', use: 'block', sites: [
    'betfair.com', 'bet365.com', 'skybet.com', 'paddypower.com',
    'williamhill.com', 'ladbrokes.com', 'coral.co.uk', 'betfred.com',
    'betway.com', 'unibet.co.uk', '888.com', 'pokerstars.com', 'pokerstars.uk',
    'draftkings.com', 'fanduel.com', 'betmgm.com', 'stake.com',
    'polymarket.com', 'kalshi.com'] },
  { id: 'messaging', name: 'Messaging', use: 'block', sites: [
    'whatsapp.com', 'messenger.com', 'discord.com', 'telegram.org',
    'messages.google.com', 'wechat.com', 'wa.me', 'm.me', 'discord.gg',
    'discordapp.com', 't.me', 'groupme.com'] },

  // Usually allowed. Each office suite brings its own sign-in pages, or allow
  // mode would let the document through and stop the login in front of it.
  { id: 'google', name: 'Google Workspace', use: 'allow', sites: [
    'docs.google.com', 'drive.google.com', 'mail.google.com',
    'calendar.google.com', 'meet.google.com', 'keep.google.com',
    'chat.google.com', 'sites.google.com', 'script.google.com',
    'classroom.google.com', 'contacts.google.com', 'tasks.google.com',
    'groups.google.com', 'myaccount.google.com', 'admin.google.com',
    'forms.gle', 'accounts.google.com', 'googleusercontent.com',
    // A step of Google's own sign-in, not YouTube: see Video's except.
    'accounts.youtube.com'] },
  { id: 'microsoft', name: 'Microsoft 365', use: 'allow', sites: [
    'outlook.office.com', 'teams.microsoft.com', 'sharepoint.com',
    'onedrive.com', 'office.com', 'cloud.microsoft', 'microsoft365.com',
    'office365.com', 'live.com', 'onenote.com', 'powerbi.com', 'aka.ms',
    'account.microsoft.com', 'login.microsoftonline.com', 'microsoftonline.com',
    'login.microsoft.com', 'login.windows.net'] },
  { id: 'meetings', name: 'Chat and meetings', use: 'allow', sites: [
    'slack.com', 'zoom.us', 'teams.microsoft.com', 'meet.google.com',
    'webex.com', 'loom.com', 'zoom.com', 'teams.live.com', 'whereby.com',
    'meet.jit.si', 'goto.com', 'gotomeeting.com', 'calendly.com'] },
  { id: 'projects', name: 'Notes and projects', use: 'allow', sites: [
    'notion.so', 'trello.com', 'asana.com', 'atlassian.net', 'miro.com',
    'figma.com', 'notion.site', 'atlassian.com', 'monday.com', 'linear.app',
    'airtable.com', 'clickup.com', 'todoist.com', 'evernote.com', 'coda.io',
    'basecamp.com', 'smartsheet.com', 'wrike.com', 'canva.com', 'lucid.app',
    'lucidchart.com', 'excalidraw.com', 'whimsical.com', 'mural.co',
    'obsidian.md', 'craft.do', 'hackmd.io', 'overleaf.com', 'dropbox.com',
    'box.com', 'zoho.com', 'quip.com'] },
  { id: 'code', name: 'Code', use: 'allow', sites: [
    'github.com', 'gitlab.com', 'stackoverflow.com', 'developer.mozilla.org',
    'npmjs.com', 'pypi.org', 'githubusercontent.com', 'github.io',
    'bitbucket.org', 'codeberg.org', 'stackexchange.com', 'superuser.com',
    'serverfault.com', 'askubuntu.com', 'learn.microsoft.com', 'python.org',
    'nodejs.org', 'typescriptlang.org', 'react.dev', 'rust-lang.org',
    'docs.rs', 'crates.io', 'go.dev', 'readthedocs.io', 'readthedocs.org',
    'devdocs.io', 'cppreference.com', 'w3schools.com', 'regex101.com',
    'arduino.cc', 'espressif.com', 'huggingface.co', 'kaggle.com',
    'colab.research.google.com', 'jupyter.org', 'docker.com', 'kubernetes.io',
    'aws.amazon.com', 'cloud.google.com', 'portal.azure.com', 'vercel.com',
    'netlify.com', 'codepen.io', 'replit.com', 'codesandbox.io',
    'sourceforge.net'] },
  { id: 'reference', name: 'Search and reference', use: 'allow', sites: [
    'www.google.com', 'wikipedia.org', 'duckduckgo.com', 'wolframalpha.com',
    'translate.google.com', 'deepl.com', 'www.google.co.uk', 'bing.com',
    'ecosia.org', 'search.brave.com', 'startpage.com', 'kagi.com',
    'wiktionary.org', 'wikidata.org', 'wikimedia.org', 'britannica.com',
    'dictionary.cambridge.org', 'merriam-webster.com', 'oed.com',
    'collinsdictionary.com', 'dictionary.com', 'thesaurus.com',
    'wordreference.com', 'maps.google.com', 'openstreetmap.org',
    'archive.org'] },
  { id: 'research', name: 'Research papers', use: 'allow', sites: [
    'scholar.google.com', 'pubmed.ncbi.nlm.nih.gov', 'arxiv.org',
    'researchgate.net', 'semanticscholar.org', 'zotero.org',
    'ncbi.nlm.nih.gov', 'europepmc.org', 'biorxiv.org', 'medrxiv.org',
    'nature.com', 'science.org', 'cell.com', 'sciencedirect.com',
    'springer.com', 'wiley.com', 'tandfonline.com', 'sagepub.com',
    'academic.oup.com', 'cambridge.org', 'plos.org', 'frontiersin.org',
    'mdpi.com', 'elifesciences.org', 'pnas.org', 'bmj.com', 'thelancet.com',
    'nejm.org', 'jstor.org', 'ieee.org', 'acm.org', 'ssrn.com',
    'connectedpapers.com', 'doi.org', 'orcid.org', 'mendeley.com',
    'paperpile.com', 'zenodo.org', 'figshare.com', 'osf.io', 'openalex.org',
    'unpaywall.org', 'ebi.ac.uk', 'ensembl.org', 'uniprot.org',
    'genome.ucsc.edu', 'bioconductor.org'] },
  { id: 'ai', name: 'AI assistants', use: 'allow', sites: [
    'claude.ai', 'chatgpt.com', 'gemini.google.com', 'perplexity.ai',
    'mistral.ai', 'deepseek.com', 'claude.com', 'anthropic.com', 'openai.com',
    'notebooklm.google.com', 'aistudio.google.com', 'copilot.microsoft.com',
    'copilot.cloud.microsoft', 'grok.com', 'meta.ai', 'poe.com'] },
];

// Addresses on the owner's own network are never held back, in either mode:
// the cube above all, whichever of its addresses the browser is using - its
// .local name, the numeric address its router gave it today, or the setup
// network's 192.168.4.1 - and with it the router, a printer, a NAS. The cube's
// pages must stay open while a timer runs, or the owner could not end the
// timer from the dashboard; and a numeric address that moves with the lease
// cannot be listed once and trusted. Matched as the whole host, so
// "192.168.1.5.example.com" is not let through.
//
// Three patterns, one rule each, rather than one alternation: Chromium
// compiles a rule's regexFilter with RE2 under a 2 KB memory limit, and the
// single pattern this replaced was over it. The browser refused that rule,
// the lock cleared every rule rather than leave half a set standing, and the
// badge said Locked while every site stayed open.
// tests/focus_lock_browser_test.js asks a real Chromium about each one.
const LOCAL_PATTERNS = [
  '^https?://(localhost|127(\\.\\d{1,3}){3}|10(\\.\\d{1,3}){3})(:\\d+)?([/?#]|$)',
  '^https?://(192\\.168(\\.\\d{1,3}){2}|172\\.(1[6-9]|2\\d|3[01])(\\.\\d{1,3}){2}|' +
    '169\\.254(\\.\\d{1,3}){2})(:\\d+)?([/?#]|$)',
  '^https?://[a-z0-9.-]+\\.(local|lan|home\\.arpa|internal)(:\\d+)?([/?#]|$)',
];

// What a list holds when it is first used: the shared list for a new install,
// and a side's own list the first time a side is given one.
const STARTER_GROUPS = {
  allow: ['google', 'microsoft', 'meetings', 'reference'],
  block: ['social', 'video'],
};

function starterList() {
  return {
    // 'allow': only the chosen sites open while focusing. 'block': only the
    // chosen sites are held back.
    mode: 'allow',
    allowGroups: [...STARTER_GROUPS.allow],
    allowlist: [], // bare domains of the owner's own
    blockGroups: [...STARTER_GROUPS.block],
    blocklist: [],
  };
}

// The stored layout's version. 0.7.0 holds a shared list and a list per side
// where 0.6.0 held one list. Layout 2 is what 0.8.1 - the lock beside cube
// 2.1.1 - stores, and every later version keeps what the owner set in it: a
// new layout raises SETTINGS_LAYOUT and adds a step to migrateSettings(), and
// never clears the store (tests/compat/v2.1.1). A layout from before 0.7.0 is
// still cleared whole, link included, and the settings page opens to set it
// again. See ensureSettingsLayout().
const SETTINGS_LAYOUT = 2;
// The oldest layout carried forward rather than cleared. It never moves.
const OLDEST_KEPT_LAYOUT = 2;

const SIDES = [1, 2, 3, 4];

const SETTINGS_DEFAULTS = {
  layout: SETTINGS_LAYOUT,
  link: '', // full link copied from the cube dashboard's Focus link card
  shared: starterList(),
  // Per side, 'shared' or 'own'; a side's own list lives in lists[side].
  sideUse: { 1: 'shared', 2: 'shared', 3: 'shared', 4: 'shared' },
  lists: { 1: starterList(), 2: starterList(), 3: starterList(), 4: starterList() },
  // A break is time the cube hands back: every site open unless the owner
  // asks for the shared list to hold through it ('shared').
  breaks: 'open',
  intervalSec: 30, // floored to about 30 s by the browser's alarms
  failOpen: true, // an unreachable cube must not wall the whole browser
  notify: true, // say so on the desktop when a Pomodoro or a break is over
};

// Lifts a stored layout from OLDEST_KEPT_LAYOUT to SETTINGS_LAYOUT, one step
// per layout, each keeping every field it does not change. There is no step
// yet: layout 2 is the current one.
function migrateSettings(stored) {
  return { ...stored, layout: SETTINGS_LAYOUT };
}

// True when it cleared something an earlier version stored, so the update
// can open the settings page for the owner to set the lock up again. A layout
// it can carry forward is migrated in place and reads as nothing cleared.
async function ensureSettingsLayout() {
  const stored = await api.storage.local.get(null);
  if (stored.layout === SETTINGS_LAYOUT) return false;
  if (Number.isInteger(stored.layout) && stored.layout >= OLDEST_KEPT_LAYOUT &&
      stored.layout < SETTINGS_LAYOUT) {
    await api.storage.local.set(migrateSettings(stored));
    return false;
  }
  await api.storage.local.clear();
  await api.storage.local.set({ layout: SETTINGS_LAYOUT });
  return Object.keys(stored).length > 0;
}

async function loadSettings() {
  const stored = await api.storage.local.get(SETTINGS_DEFAULTS);
  return { ...SETTINGS_DEFAULTS, ...stored };
}

// The list that governs this moment, or null for "hold nothing back". A work
// timer uses its side's list - its own, or the shared one; a side the cube
// does not name (0, or a cube from before 1.8) uses the shared list. A break
// holds nothing back unless the owner chose the shared list for breaks.
function listFor(s, side, onBreak) {
  if (onBreak) return s.breaks === 'shared' ? s.shared : null;
  if (SIDES.includes(side) && s.sideUse && s.sideUse[side] === 'own' && s.lists && s.lists[side]) {
    return s.lists[side];
  }
  return s.shared;
}

// The domains a list resolves to: its ticked groups plus the owner's own,
// without repeats, and the subdomains a block must step around.
function resolveList(list) {
  const mode = list.mode === 'block' ? 'block' : 'allow';
  const groupIds = (mode === 'allow' ? list.allowGroups : list.blockGroups) || [];
  const own = (mode === 'allow' ? list.allowlist : list.blocklist) || [];
  const domains = new Set(own);
  const except = new Set();
  for (const g of SITE_GROUPS) {
    if (!groupIds.includes(g.id)) continue;
    g.sites.forEach((d) => domains.add(d));
    (g.except || []).forEach((d) => except.add(d));
  }
  return { mode, domains: [...domains], except: [...except] };
}

// Every list the settings can put in force, for the permissions asked at Save.
function listsInUse(s) {
  const used = [s.shared];
  for (const side of SIDES) {
    if (s.sideUse[side] === 'own') used.push(s.lists[side]);
  }
  return used;
}
