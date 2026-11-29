/* altscreen.h — part of libcppinch.so (included at the end of pinch.c): a probe for CarPlay's alternate screen, test switch alt_screen.
 *
 * Does an iPhone ask this receiver for CarPlay's alternate screen, the instrument-cluster map (CarPlay Developer Guide: iOS 15.4 or
 * later, navigation apps that declare CPSupportsInstrumentClusterNavigationScene)? Connectivity's receiver (libconn_carplay.so, AirPlay
 * 280.33.8 in every NBT Evo ID6 image) announces one display and takes only the stream types 100..102 and 110: the switch in
 * AirPlayReceiverSessionSetup sends every other type, the alternate screen 111 among them, to "Unsupported stream type". A receiver
 * that has the feature announces a second display (type 111, with view areas) and the feature names; this probe does that and logs
 * what the iPhone asks for. It does not take the second stream: a SETUP for type 111 still goes to the stock code, which refuses it.
 *
 * Switch file alt_screen in the plugin's settings folder: "[width] [height] [extendedFeatures 0|1] [main type 0|1]"
 * (defaults 640 480 0 1; the guide's basic cluster configuration is 640 x 480). Read once, at the first call. Without it, every hook
 * only calls the original.
 *   AirPlayReceiverSessionPlatformCopyProperty  logs the property names asked for; for "displays", a new array: the main display
 *                     (a copy, with "type" 110 when the fourth number is 1) and an alternate one: type 111, its own uuid, the size,
 *                     30 frames a second, no input features, one view area of the whole size with a safe area of the same size
 *   AirPlayCopyServerInfo   the /info answer: logs its features, sourceVersion and extendedFeatures; with the third number 1 adds
 *                     "altScreen" and "viewAreas" to extendedFeatures
 *   AirPlayReceiverSessionSetup  logs the stream types of each SETUP and the result
 * The three are libconn_carplay.so's own exported functions, which it calls through its PLT, so they are interposed like the HID
 * functions above (signatures as in Apple's CarPlay communication plug-in; checked against the disassembly of 007_051_002). The CF
 * functions are libconn_carplay.so's own CFLite (kCFL... callbacks), looked up once. Anything missing: the original only.
 * Log: /dev/shmem/cppinch.log, lines "altscreen: ...". */

#define AS_UTF8 0x08000100u /* kCFStringEncodingUTF8 */
#define AS_TYPE_MAIN 110
#define AS_TYPE_ALT  111
#define AS_UUID "4c50a7e2-91d3-4f0b-8e6a-2b7d5c19f304" /* made up for this probe */

typedef void *(*as_prop_fn)(void *, u32, void *, void *, int *);
typedef void *(*as_info_fn)(void *, void *, void *, int *);
typedef int (*as_setup_fn)(void *, void *, void **);

struct as_cf {
  void *(*str)(void *, const char *, u32);
  int (*cstr)(void *, char *, long, u32);
  u32 (*type_of)(const void *);
  u32 (*array_type)(void);
  u32 (*dict_type)(void);
  long (*count)(const void *);
  void *(*at)(const void *, long);
  void *(*array_new)(void *, long, const void *);
  void (*append)(void *, const void *);
  void *(*dict_new)(void *, long, const void *, const void *);
  void *(*dict_copy)(void *, long, const void *);
  void *(*get)(const void *, const void *);
  void (*set)(void *, const void *, const void *);
  int (*set_int)(void *, const void *, long long);
  long long (*get_int)(const void *, const void *, int *);
  void (*release)(const void *);
  const void *array_cb, *key_cb, *val_cb;
};
static struct as_cf g_cf;
static volatile int g_as_state; /* 0 not read, 1 off, 2 on */
static int g_as_w = 640, g_as_h = 480, g_as_ext, g_as_main_type = 1, g_as_lines;

void *AirPlayReceiverSessionPlatformCopyProperty(void *, u32, void *, void *, int *);
void *AirPlayCopyServerInfo(void *, void *, void *, int *);
int AirPlayReceiverSessionSetup(void *, void *, void **);

static void *as_original(const char *name, void *self) {
  void *h = dlopen("libconn_carplay.so", 2);
  void *f = h ? dlsym(h, name) : 0;
  if (f == self) {
    log_text("altscreen: dlsym returned our own function: hook disabled");
    return 0;
  }
  return f;
}

static int as_cf_load(void) {
  void *h = dlopen("libconn_carplay.so", 2);
  if (!h)
    return 0;
  void **p[] = { (void **)&g_cf.str, (void **)&g_cf.cstr, (void **)&g_cf.type_of, (void **)&g_cf.array_type,
                 (void **)&g_cf.dict_type, (void **)&g_cf.count, (void **)&g_cf.at, (void **)&g_cf.array_new,
                 (void **)&g_cf.append, (void **)&g_cf.dict_new, (void **)&g_cf.dict_copy, (void **)&g_cf.get,
                 (void **)&g_cf.set, (void **)&g_cf.set_int, (void **)&g_cf.get_int, (void **)&g_cf.release,
                 (void **)&g_cf.array_cb, (void **)&g_cf.key_cb, (void **)&g_cf.val_cb };
  static const char *const n[] = { "CFStringCreateWithCString", "CFStringGetCString", "CFGetTypeID", "CFArrayGetTypeID",
                                   "CFDictionaryGetTypeID", "CFArrayGetCount", "CFArrayGetValueAtIndex", "CFArrayCreateMutable",
                                   "CFArrayAppendValue", "CFDictionaryCreateMutable", "CFDictionaryCreateMutableCopy",
                                   "CFDictionaryGetValue", "CFDictionarySetValue", "CFDictionarySetInt64", "CFDictionaryGetInt64",
                                   "CFRelease", "kCFLArrayCallBacksCFLTypes", "kCFLDictionaryKeyCallBacksCFLTypes",
                                   "kCFLDictionaryValueCallBacksCFLTypes" };
  for (u32 i = 0; i < sizeof n / sizeof n[0]; i++) {
    *p[i] = dlsym(h, n[i]);
    if (!*p[i]) {
      char b[96];
      snprintf(b, sizeof b, "altscreen: %s not found: probe off", n[i]);
      log_text(b);
      return 0;
    }
  }
  return 1;
}

/* the switch, once: 1 off, 2 on */
static int as_on(void) {
  if (g_as_state)
    return g_as_state == 2;
  int st = 1;
  if (flag_set("alt_screen")) {
    int v[4];
    int k = switch_numsn("alt_screen", v, 4);
    if (k >= 2 && v[0] >= 64 && v[0] <= 3840 && v[1] >= 64 && v[1] <= 2160) {
      g_as_w = v[0];
      g_as_h = v[1];
    }
    if (k >= 3)
      g_as_ext = v[2] == 1;
    if (k >= 4)
      g_as_main_type = v[3] == 1;
    if (as_cf_load())
      st = 2;
    char b[128];
    snprintf(b, sizeof b, "altscreen: probe %s: alternate display %dx%d, extendedFeatures %d, main type %d", st == 2 ? "on" : "off",
             g_as_w, g_as_h, g_as_ext, g_as_main_type);
    log_text(b);
  }
  g_as_state = st;
  return st == 2;
}

static int as_due(void) { /* at most 200 lines a Connectivity run */
  return g_as_lines++ < 200;
}

static void as_set_int(void *d, const char *key, long long v) {
  void *k = g_cf.str(0, key, AS_UTF8);
  if (!k)
    return;
  g_cf.set_int(d, k, v);
  g_cf.release(k);
}
static void as_set(void *d, const char *key, const void *v) {
  void *k = g_cf.str(0, key, AS_UTF8);
  if (!k || !v) {
    if (k)
      g_cf.release(k);
    return;
  }
  g_cf.set(d, k, v);
  g_cf.release(k);
}
static const void *as_get(const void *d, const char *key) {
  void *k = g_cf.str(0, key, AS_UTF8);
  if (!k)
    return 0;
  const void *v = g_cf.get(d, k);
  g_cf.release(k);
  return v;
}
static long long as_get_int(const void *d, const char *key, int *err) {
  void *k = g_cf.str(0, key, AS_UTF8);
  if (!k) {
    *err = -1;
    return 0;
  }
  long long v = g_cf.get_int(d, k, err);
  g_cf.release(k);
  return v;
}
static int as_is(const void *o, u32 type) {
  return o && g_cf.type_of(o) == type;
}
/* a string object as C text ("?" if it is none) */
static const char *as_text(const void *s, char *b, long n) {
  if (!s || !g_cf.cstr((void *)s, b, n, AS_UTF8))
    snprintf(b, n, "?");
  return b;
}

/* {widthPixels, heightPixels, originXPixels, originYPixels} */
static void *as_rect(int w, int h, int x, int y) {
  void *r = g_cf.dict_new(0, 0, g_cf.key_cb, g_cf.val_cb);
  if (!r)
    return 0;
  as_set_int(r, "widthPixels", w);
  as_set_int(r, "heightPixels", h);
  as_set_int(r, "originXPixels", x);
  as_set_int(r, "originYPixels", y);
  return r;
}

static void *as_alt_display(void) {
  void *d = g_cf.dict_new(0, 0, g_cf.key_cb, g_cf.val_cb);
  if (!d)
    return 0;
  void *u = g_cf.str(0, AS_UUID, AS_UTF8);
  as_set(d, "uuid", u);
  if (u)
    g_cf.release(u);
  as_set_int(d, "type", AS_TYPE_ALT);
  as_set_int(d, "widthPixels", g_as_w);
  as_set_int(d, "heightPixels", g_as_h);
  as_set_int(d, "widthPhysical", udiv((u32)g_as_w * 254u, 2000u)); /* 200 dots an inch, in mm */
  as_set_int(d, "heightPhysical", udiv((u32)g_as_h * 254u, 2000u));
  as_set_int(d, "maxFPS", 30);
  as_set_int(d, "features", 0);
  void *view = as_rect(g_as_w, g_as_h, 0, 0), *safe = as_rect(g_as_w, g_as_h, 0, 0);
  void *views = g_cf.array_new(0, 0, g_cf.array_cb);
  if (view && safe && views) {
    as_set(view, "safeArea", safe);
    g_cf.append(views, view);
    as_set(d, "viewAreas", views);
    as_set_int(d, "initialViewArea", 0);
  }
  if (view)
    g_cf.release(view);
  if (safe)
    g_cf.release(safe);
  if (views)
    g_cf.release(views);
  return d;
}

/* "displays": [main (+ type 110), alternate] in a new array; r is released. Anything fails: r as it was. */
static void *as_displays(void *r) {
  if (!as_is(r, g_cf.array_type()) || g_cf.count(r) < 1)
    return r;
  void *main0 = g_cf.at(r, 0);
  if (!as_is(main0, g_cf.dict_type()))
    return r;
  void *arr = g_cf.array_new(0, 0, g_cf.array_cb);
  void *main1 = g_cf.dict_copy(0, 0, main0);
  void *alt = as_alt_display();
  if (!arr || !main1 || !alt) {
    if (arr)
      g_cf.release(arr);
    if (main1)
      g_cf.release(main1);
    if (alt)
      g_cf.release(alt);
    return r;
  }
  int err = 0;
  long long w = as_get_int(main0, "widthPixels", &err), h = as_get_int(main0, "heightPixels", &err);
  if (g_as_main_type)
    as_set_int(main1, "type", AS_TYPE_MAIN);
  g_cf.append(arr, main1);
  for (long i = 1; i < g_cf.count(r); i++) /* (the stock list has one) */
    g_cf.append(arr, g_cf.at(r, i));
  g_cf.append(arr, alt);
  g_cf.release(main1);
  g_cf.release(alt);
  g_cf.release(r); /* main0 belonged to r: not used after this */
  if (as_due()) {
    char b[128];
    snprintf(b, sizeof b, "altscreen: displays: main %dx%d, alternate %dx%d added (%d entries)", (int)w, (int)h, g_as_w, g_as_h,
             (int)g_cf.count(arr));
    log_text(b);
  }
  return arr;
}

void *AirPlayReceiverSessionPlatformCopyProperty(void *session, u32 flags, void *key, void *qualifier, int *err) {
  static as_prop_fn orig;
  if (!orig)
    orig = (as_prop_fn)as_original("AirPlayReceiverSessionPlatformCopyProperty",
                                   (void *)AirPlayReceiverSessionPlatformCopyProperty);
  if (!orig) {
    if (err)
      *err = -6735; /* kUnsupportedErr */
    return 0;
  }
  void *r = orig(session, flags, key, qualifier, err);
  if (!as_on())
    return r;
  char k[48];
  as_text(key, k, sizeof k);
  int displays = 0;
  for (const char *a = k, *b = "displays";; a++, b++) {
    if (*a != *b)
      break;
    if (!*a) {
      displays = 1;
      break;
    }
  }
  if (as_due()) {
    char b[96];
    snprintf(b, sizeof b, "altscreen: property %s -> %s", k, r ? "value" : "none");
    log_text(b);
  }
  return displays && r && (!err || !*err) ? as_displays(r) : r;
}

void *AirPlayCopyServerInfo(void *a, void *b, void *c, int *err) {
  static as_info_fn orig;
  if (!orig)
    orig = (as_info_fn)as_original("AirPlayCopyServerInfo", (void *)AirPlayCopyServerInfo);
  if (!orig) {
    if (err)
      *err = -6735;
    return 0;
  }
  void *info = orig(a, b, c, err);
  if (!as_on() || !as_is(info, g_cf.dict_type()))
    return info;
  char line[256], t[48];
  int e = 0;
  long long features = as_get_int(info, "features", &e);
  int n = snprintf(line, sizeof line, "altscreen: info: features 0x%08x%08x sourceVersion %s extendedFeatures", (u32)(features >> 32),
                   (u32)features, as_text(as_get(info, "sourceVersion"), t, sizeof t));
  const void *ext = as_get(info, "extendedFeatures");
  if (as_is(ext, g_cf.array_type()))
    for (long i = 0; i < g_cf.count(ext) && n < (int)sizeof line - 40; i++)
      n += snprintf(line + n, sizeof line - n, " %s", as_text(g_cf.at(ext, i), t, sizeof t));
  else
    snprintf(line + n, sizeof line - n, " (none)");
  if (as_due())
    log_text(line);
  if (!g_as_ext)
    return info;
  void *copy = g_cf.dict_copy(0, 0, info);
  void *arr = g_cf.array_new(0, 0, g_cf.array_cb);
  void *s1 = g_cf.str(0, "altScreen", AS_UTF8), *s2 = g_cf.str(0, "viewAreas", AS_UTF8);
  if (copy && arr && s1 && s2) {
    if (as_is(ext, g_cf.array_type()))
      for (long i = 0; i < g_cf.count(ext); i++)
        g_cf.append(arr, g_cf.at(ext, i));
    g_cf.append(arr, s1);
    g_cf.append(arr, s2);
    as_set(copy, "extendedFeatures", arr);
    g_cf.release(info);
    info = copy;
    copy = 0;
    if (as_due())
      log_text("altscreen: info: altScreen and viewAreas added to extendedFeatures");
  }
  if (copy)
    g_cf.release(copy);
  if (arr)
    g_cf.release(arr);
  if (s1)
    g_cf.release(s1);
  if (s2)
    g_cf.release(s2);
  return info;
}

int AirPlayReceiverSessionSetup(void *session, void *request, void **response) {
  static as_setup_fn orig;
  if (!orig)
    orig = (as_setup_fn)as_original("AirPlayReceiverSessionSetup", (void *)AirPlayReceiverSessionSetup);
  if (!orig)
    return -6735;
  if (!as_on())
    return orig(session, request, response);
  char line[160];
  int n = snprintf(line, sizeof line, "altscreen: SETUP");
  const void *streams = as_is(request, g_cf.dict_type()) ? as_get(request, "streams") : 0;
  if (as_is(streams, g_cf.array_type())) {
    n += snprintf(line + n, sizeof line - n, " streams");
    for (long i = 0; i < g_cf.count(streams) && n < (int)sizeof line - 40; i++) {
      const void *s = g_cf.at(streams, i);
      int e = 0;
      long long type = as_is(s, g_cf.dict_type()) ? as_get_int(s, "type", &e) : -1;
      n += snprintf(line + n, sizeof line - n, " %d%s", (int)type, type == AS_TYPE_ALT ? " (alternate screen)" : "");
    }
  } else
    n += snprintf(line + n, sizeof line - n, " session");
  int r = orig(session, request, response);
  snprintf(line + n, sizeof line - n, " -> %d", r);
  if (as_due())
    log_text(line);
  return r;
}
