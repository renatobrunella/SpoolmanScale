// The OpenSpool record, and FilaMan's, which is the same JSON under another
// protocol name: one NDEF record on an NTAG, built, written and read back.
#include "tag_write.h"

#include <ArduinoJson.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/nfc.h"
#include "services/spool_url.h"
#include "services/tag_write_internal.h"

using namespace tagw;

// sdfp fork: the NDEF message is one application/json record (header D2 =
// MB|ME|SR, TNF 2, media type), or a URI record (TNF 1, type "U"), or a URI
// record followed by the JSON one.
//
// The JSON payload stays capped at NDEF_JSON_MAX so the plain OpenSpool record
// keeps its one byte TLV length, byte for byte what upstream writes. A URI and a
// JSON record together can pass 254, and then the TLV takes its three byte form
// (0xFF, length high, length low), which readOpenSpool() reads as well.

// The TLV around a message of msg_len bytes, the terminator, and rounding up to
// whole 4 byte pages, because that is the unit a write goes in.
size_t tagw::ndefTlvSize(size_t msg_len) {
  const size_t n = (msg_len <= 254 ? 2 : 4) + msg_len + 1;
  return n + ((4 - (n % 4)) % 4);
}

// The plain OpenSpool record: header, type length, payload length, the media
// type, the payload.
size_t tagNdefSizeFor(size_t json_len) {
  return ndefTlvSize(3 + 16 + json_len);
}

static const char NDEF_JSON_TYPE[] = "application/json";
#define NDEF_MB 0x80
#define NDEF_ME 0x40
#define NDEF_SR 0x10

// One short record: header flags (MB/ME), TNF, type, payload.
struct NdefRec {
  uint8_t flags, tnf;
  const char *type;
  const uint8_t *payload;
  size_t plen;
};

// One short record into out at *at. False when it would not fit `cap`.
static bool ndefRecord(uint8_t *out, size_t cap, size_t *at, const NdefRec &r) {
  const size_t tlen = strlen(r.type);
  if (r.plen > 255 || tlen > 255 || *at + 3 + tlen + r.plen > cap) return false;
  out[(*at)++] = (uint8_t)(r.flags | NDEF_SR | r.tnf);
  out[(*at)++] = (uint8_t)tlen;
  out[(*at)++] = (uint8_t)r.plen;
  memcpy(out + *at, r.type, tlen);       *at += tlen;
  memcpy(out + *at, r.payload, r.plen);  *at += r.plen;
  return true;
}

// Writes an NDEF message - one or more records, already laid out - wrapped in
// its TLV. `what` names the content in the "needs N bytes" message.
static bool writeNdefMessage(const uint8_t *msg, size_t msg_len, const char *what) {
  if (!msg_len || msg_len > NDEF_MSG_MAX) return false;

  // Settled before a single byte is laid out: the same arithmetic the preview
  // uses, so a tag the page called too small is exactly the one that fails here.
  const int i_need = (int)ndefTlvSize(msg_len);
  {
    const uint8_t need_last = (uint8_t)(4 + (i_need + 3) / 4 - 1);
    const uint8_t last = lastUserPage();
    if (need_last > last) {
      // Two different faults used to read as one. A tag whose capability
      // container is blank reports no size at all, and lastUserPage() then
      // assumes the smallest NTAG - so an NTAG215 with 496 bytes free was
      // turned away claiming it held 144, which sends the owner looking for a
      // bigger tag instead of formatting the one in their hand.
      if (!tagUserBytes())
        tagWriteFail(TW_ERR_SPACE,
                     "Tag reports no size. Format it as NDEF once, then retry");
      else
        tagWriteFail(TW_ERR_SPACE, "%s needs %d bytes, this tag holds %u",
                     what, i_need, (unsigned)((last - 3) * 4));
      return false;
    }
  }

  uint8_t buf[NDEF_MSG_MAX + 8];
  int i = 0;
  buf[i++] = 0x03;                       // NDEF message TLV
  if (msg_len <= 254) {
    buf[i++] = (uint8_t)msg_len;
  } else {
    buf[i++] = 0xFF;                     // three byte length form
    buf[i++] = (uint8_t)(msg_len >> 8);
    buf[i++] = (uint8_t)(msg_len & 0xFF);
  }
  memcpy(buf + i, msg, msg_len); i += (int)msg_len;
  buf[i++] = 0xFE;                       // terminator
  while (i % 4) buf[i++] = 0x00;

  // The TLV header sits in the first page and is written last, after that
  // page has been blanked: a tag lifted mid-write then reads as empty, not
  // as a record whose length byte points into whatever the pages held
  // before. The header and the last page are read back - the two that
  // decide whether a reader sees a whole record.
  const uint8_t zero[4] = { 0, 0, 0, 0 };
  // Every page of the record, and the first one twice.
  progressBegin((uint16_t)(i / 4 + 1));
  if (!wrPage(NTAG_FIRST_USER_PAGE, zero)) return false;
  for (int off = 4; off < i; off += 4)
    if (!wrPage((uint8_t)(NTAG_FIRST_USER_PAGE + off / 4), buf + off)) return false;
  if (!wrPage(NTAG_FIRST_USER_PAGE, buf)) return false;

  const int last_off = i - 4;
  if (!rdPageIs(NTAG_FIRST_USER_PAGE, buf) ||
      (last_off > 0 && !rdPageIs((uint8_t)(NTAG_FIRST_USER_PAGE + last_off / 4), buf + last_off))) {
    tagWriteFail(TW_ERR_WRITE, "Tag did not keep the record - hold it still and retry");
    return false;
  }
  return true;
}

// Wraps a JSON document in the NDEF TLV an OpenSpool reader expects.
bool tagw::writeNdefJson(const char *json) {
  const size_t n = strlen(json);
  if (!n || n > NDEF_JSON_MAX) return false;
  uint8_t msg[NDEF_MSG_MAX];
  size_t at = 0;
  if (!ndefRecord(msg, sizeof(msg), &at,
                  { NDEF_MB | NDEF_ME, 0x02, NDEF_JSON_TYPE, (const uint8_t *)json, n }))
    return false;
  return writeNdefMessage(msg, at, "OpenSpool");
}

// ---- sdfp fork: the spool URL -----------------------------------------------
// URI record payload: an identifier code standing for the scheme (0x04 is
// "https://", NFC Forum URI RTD), then the rest. Exactly what a phone writes
// for https://spooldb.com/s/<code>, so tags from either reader look the same.

// The URI record payload for a short code into out; its length, 0 if invalid.
static size_t spoolUrlPayload(const char *code, uint8_t *out, size_t cap) {
  const size_t clen = strlen(code);
  const size_t n = 1 + strlen(SPOOL_URL_REST) + clen;
  if (!clen || clen > 20 || n > cap) return 0;
  for (const char *c = code; *c; c++)
    if (!isalnum((unsigned char)*c) && *c != '-' && *c != '_') return 0;
  out[0] = 0x04;
  memcpy(out + 1, SPOOL_URL_REST, strlen(SPOOL_URL_REST));
  memcpy(out + 1 + strlen(SPOOL_URL_REST), code, clen);
  return n;
}

size_t tagw::buildUrlMessage(const char *code, const char *json, uint8_t *msg, size_t cap) {
  uint8_t uri[48];
  const size_t ulen = spoolUrlPayload(code, uri, sizeof(uri));
  if (!ulen) return 0;
  size_t at = 0;
  const bool both = json && json[0];
  if (!ndefRecord(msg, cap, &at,
                  { (uint8_t)(NDEF_MB | (both ? 0 : NDEF_ME)), 0x01, "U", uri, ulen }))
    return 0;
  if (both && !ndefRecord(msg, cap, &at,
                          { NDEF_ME, 0x02, NDEF_JSON_TYPE, (const uint8_t *)json, strlen(json) }))
    return 0;
  return at;
}

void tagw::spoolShortCode(JsonObjectConst sp, char *out, size_t out_len) {
  out[0] = 0;
  const char *s = sp["extra"]["sdfp_short_code"] | "";
  size_t len = strlen(s);
  if (len >= 2 && s[0] == '"' && s[len - 1] == '"') { s++; len -= 2; }
  if (len >= out_len) len = out_len - 1;
  memcpy(out, s, len);
  out[len] = 0;
}

bool tagw::writeSpoolUrl(JsonObjectConst sp, const AceFields *f, int spool_id,
                         TagFormat fmt) {
  char code[24];
  spoolShortCode(sp, code, sizeof(code));
  if (!code[0]) {
    tagWriteFail(TW_ERR_BACKEND,
                 "Spool %d has no sdfp short code - import it with sdfp first", spool_id);
    return false;
  }
  char json[224] = "";
  if (fmt == TAG_FMT_URL_OPENSPOOL &&
      !buildOpenSpoolJson(f, spool_id, TAG_FMT_OPENSPOOL, json, sizeof(json))) return false;
  uint8_t msg[NDEF_MSG_MAX];
  const size_t n = buildUrlMessage(code, json, msg, sizeof(msg));
  if (!n) {
    tagWriteFail(TW_ERR_BACKEND, "Spool code '%s' cannot go in a URL", code);
    return false;
  }
  return writeNdefMessage(msg, n, tagFormatLabel(fmt));
}

static const char* protoName(TagFormat fmt) {
  return fmt == TAG_FMT_FILAMAN ? "filaman" : "openspool";
}

// Two names for the same number, because two readers look for two different
// keys. sm_id is the OpenSpool convention this firmware has always written and
// what OpenSpoolman resolves. spool_id is what FilaMan's own reader looks for -
// the word sm_id does not appear anywhere in FilaMan, and a record carrying
// only that one arrives there as spool 0. Neither replaces the other.
int tagw::buildOpenSpoolJson(const AceFields *f, int spool_id, TagFormat fmt,
                             char *json, size_t json_len) {
  int n = snprintf(json, json_len,
    "{\"protocol\":\"%s\",\"version\":\"1.0\",\"type\":\"%s\","
    "\"color_hex\":\"%02X%02X%02X\",\"brand\":\"%s\","
    "\"min_temp\":\"%u\",\"max_temp\":\"%u\","
    "\"spool_id\":%d,\"sm_id\":%d}",
    protoName(fmt), f->material, f->r, f->g, f->b, f->brand,
    (unsigned)f->et_lo, (unsigned)f->et_hi, spool_id, spool_id);
  return (n > 0 && n < (int)json_len) ? n : 0;
}

bool tagw::writeOpenSpool(const AceFields *f, int spool_id, TagFormat fmt) {
  char json[224];
  if (!buildOpenSpoolJson(f, spool_id, fmt, json, sizeof(json))) return false;
  return writeNdefJson(json);
}

// FilaMan can be set to write the record under either of two protocol names,
// and both hold the same fields - the choice is a label. Reading the value out
// rather than looking for the bare word anywhere in the record is what keeps a
// filament brand called Filaman from being taken for a protocol.
static bool isSupportedRecord(const char *json) {
  JsonDocument d;
  if (deserializeJson(d, json)) return false;
  const char *proto = d["protocol"] | "";
  return !strcmp(proto, "openspool") || !strcmp(proto, "filaman");
}

// URI identifier codes 0x00-0x04 (NFC Forum URI RTD), the ones in real use.
static const char *const URI_PREFIX[] = {
  "", "http://www.", "https://www.", "http://", "https://"
};

// Reads the NDEF message back and walks its records. The JSON payload goes to
// out (the OpenSpool record; or, as upstream does, a first record nothing
// claims, so the raw view can show it), and - sdfp fork - the short code of a
// spooldb.com spool URL to code. True when out holds a supported record.
bool tagw::readOpenSpool(char *out, size_t out_len, char *code, size_t code_len) {
  out[0] = 0;
  if (code && code_len) code[0] = 0;
  // Zeroed: only the pages the TLV claims are read, and a record that says it
  // reaches past them must copy zeros, not whatever the stack held before.
  uint8_t buf[NDEF_MSG_MAX + 8] = {0};
  // The first READ brings pages 4 to 7, the rest follow four at a time.
  if (!readPages(NTAG_FIRST_USER_PAGE, NFC_NTAG_PAGES_PER_READ, buf)) return false;
  if (buf[0] != 0x03) return false;          // not an NDEF TLV, stop here
  int hdr = 2, len = buf[1];
  if (len == 0xFF) {                         // three byte length form
    hdr = 4;
    len = (buf[2] << 8) | buf[3];
  }
  const int need = hdr + len;
  const int pages = (need + 3) / 4;
  if (pages > (int)sizeof(buf) / 4) return false;
  if (pages > NFC_NTAG_PAGES_PER_READ &&
      !readPages(NTAG_FIRST_USER_PAGE + NFC_NTAG_PAGES_PER_READ,
                 (uint16_t)(pages - NFC_NTAG_PAGES_PER_READ),
                 buf + NFC_NTAG_PAGES_PER_READ * NTAG_BYTES_PER_PAGE)) {
    return false;
  }
  if (len < 3) return false;

  bool supported = false;
  bool first = true;
  int p = hdr;
  const int end = hdr + len;   // within what was read, not merely within the buffer
  while (p + 3 <= end) {
    const uint8_t h = buf[p];
    const uint8_t tnf = h & 0x07;
    const bool sr = h & NDEF_SR, il = h & 0x08, chunk = h & 0x20;
    int q = p + 1;
    const int tlen = buf[q++];
    int plen;
    if (sr) {
      plen = buf[q++];
    } else {
      if (q + 4 > end) break;
      plen = (buf[q] << 24) | (buf[q + 1] << 16) | (buf[q + 2] << 8) | buf[q + 3];
      q += 4;
    }
    const int idlen = il ? buf[q++] : 0;
    const int type_at = q, pay_at = q + tlen + idlen;
    if (plen < 0 || pay_at + plen > end) break;
    if (!chunk) {
      if (tnf == 0x01 && tlen == 1 && buf[type_at] == 'U' && plen >= 1 && code && code_len &&
          !code[0]) {
        char url[96];
        const uint8_t id = buf[pay_at];
        snprintf(url, sizeof(url), "%s%.*s", id < 5 ? URI_PREFIX[id] : "",
                 plen - 1, (const char *)buf + pay_at + 1);
        spoolUrlShortCode(url, code, code_len);
      } else if (tnf == 0x02 && tlen == 16 && !memcmp(buf + type_at, NDEF_JSON_TYPE, 16) &&
                 !supported) {
        size_t copy = (size_t)plen < out_len - 1 ? (size_t)plen : out_len - 1;
        memcpy(out, buf + pay_at, copy);
        out[copy] = 0;
        supported = isSupportedRecord(out);
      } else if (first && !out[0] && plen > 0) {
        // Not a record anything here reads: kept for the raw view, as the
        // reader always did with a first record.
        size_t copy = (size_t)plen < out_len - 1 ? (size_t)plen : out_len - 1;
        memcpy(out, buf + pay_at, copy);
        out[copy] = 0;
      }
    }
    first = false;
    p = pay_at + plen;
    if (h & NDEF_ME) break;
  }
  if (!supported && code && code[0] && out[0] && !isSupportedRecord(out)) out[0] = 0;
  return supported;
}

// OpenSpool carries the temperatures as JSON strings - "min_temp":"200" - and
// that is what this firmware, FilaMan and the OpenSpool tools all write. Read
// with `| 0` ArduinoJson answers 0 for a string, which is why the preview said
// "Duese -" next to a tag that plainly carried 200-220 C. Takes either shape.
static uint16_t jsonTemp(JsonVariantConst v) {
  if (v.is<unsigned>() || v.is<int>() || v.is<float>()) return (uint16_t)(v | 0);
  const char* s = v | "";
  return s[0] ? (uint16_t)atoi(s) : 0;
}

void tagw::describeOpenSpool(const char *json, char *out, size_t out_len, TagInfo *ti) {
  if (ti) { memset(ti, 0, sizeof(*ti)); snprintf(ti->fmt, sizeof(ti->fmt), "OpenSpool"); }
  JsonDocument d;
  if (deserializeJson(d, json)) { snprintf(out, out_len, "OpenSpool: unreadable"); return; }
  snprintf(out, out_len, "OpenSpool: %s %s, #%s, %s-%sC",
           d["brand"] | "?", d["type"] | "?", d["color_hex"] | "?",
           d["min_temp"] | "?", d["max_temp"] | "?");
  if (!ti) return;
  ti->spool_id = d["spool_id"] | (d["sm_id"] | 0);
  snprintf(ti->proto, sizeof(ti->proto), "%s", d["protocol"] | "");
  snprintf(ti->version, sizeof(ti->version), "%s", d["version"] | "");
  snprintf(ti->brand, sizeof(ti->brand), "%s", d["brand"] | "");
  snprintf(ti->material, sizeof(ti->material), "%s", d["type"] | "");
  const char *hex = d["color_hex"] | "";
  if (*hex == '#') hex++;
  unsigned r = 0, g = 0, b = 0;
  if (strlen(hex) >= 6 && sscanf(hex, "%02x%02x%02x", &r, &g, &b) == 3) {
    ti->has_color = true;
    ti->r = (uint8_t)r; ti->g = (uint8_t)g; ti->b = (uint8_t)b;
  }
  ti->et_lo = jsonTemp(d["min_temp"]);
  ti->et_hi = jsonTemp(d["max_temp"]);
}
