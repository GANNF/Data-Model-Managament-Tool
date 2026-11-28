#include "excel.h"
#include "util.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace dm {
namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

void setError(std::wstring* error, const std::wstring& text) {
    if (error) *error = text;
}

std::string asciiLower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::string xmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        default:
            // XML 1.0 forbids most C0 control characters; a stray \v or \f
            // (common when pasting from terminals/PDFs) would corrupt the sheet.
            if ((unsigned char)c < 0x20 && c != '\t' && c != '\n' && c != '\r') out.push_back(' ');
            else out.push_back(c);
            break;
        }
    }
    return out;
}

std::string xmlEscapeW(const std::wstring& s) { return xmlEscape(wideToUtf8(s)); }

void appendUtf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) out.push_back((char)cp);
    else if (cp <= 0x7FF) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

std::string xmlUnescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (s[i] != '&') { out.push_back(s[i++]); continue; }
        size_t semi = s.find(';', i + 1);
        if (semi == std::string::npos) { out.push_back(s[i++]); continue; }
        std::string ent = s.substr(i + 1, semi - i - 1);
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else if (!ent.empty() && ent[0] == '#') {
            unsigned cp = 0;
            bool ok = false;
            if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X')) {
                cp = (unsigned)std::strtoul(ent.c_str() + 2, nullptr, 16);
                ok = true;
            } else {
                cp = (unsigned)std::strtoul(ent.c_str() + 1, nullptr, 10);
                ok = true;
            }
            if (ok && cp != 0 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) appendUtf8(out, cp);
        } else {
            out += "&" + ent + ";";
        }
        i = semi + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------
// DEFLATE (raw RFC 1951) — only what is needed to read XLSX zip entries.
// ---------------------------------------------------------------------------

class BitReader {
public:
    BitReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    bool get(int n, uint32_t& out) {
        if (n == 0) { out = 0; return true; }
        while (bits_ < n) {
            if (pos_ >= size_) return false;
            buf_ |= (uint64_t)data_[pos_++] << bits_;
            bits_ += 8;
        }
        out = (uint32_t)(buf_ & ((1ULL << n) - 1));
        buf_ >>= n;
        bits_ -= n;
        return true;
    }
    void align() { buf_ = 0; bits_ = 0; }
    size_t pos() const { return pos_; }
private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    uint64_t buf_ = 0;
    int bits_ = 0;
};

struct Huffman {
    std::array<int, 16> count{};
    std::vector<int> symbol;
    bool build(const std::vector<int>& lengths) {
        count.fill(0);
        for (int len : lengths) {
            if (len < 0 || len > 15) return false;
            ++count[(size_t)len];
        }
        int left = 1;
        for (int len = 1; len <= 15; ++len) {
            left = (left << 1) - count[(size_t)len];
            if (left < 0) return false;
        }
        std::array<int, 16> offs{};
        int sum = 0;
        for (int len = 1; len <= 15; ++len) { offs[(size_t)len] = sum; sum += count[(size_t)len]; }
        symbol.assign((size_t)sum, 0);
        for (size_t i = 0; i < lengths.size(); ++i) {
            if (lengths[i]) symbol[(size_t)offs[(size_t)lengths[i]]++] = (int)i;
        }
        return true;
    }
    int decode(BitReader& br) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; ++len) {
            uint32_t bit = 0;
            if (!br.get(1, bit)) return -1;
            code |= (int)bit;
            int cnt = count[(size_t)len];
            if (code - first < cnt) return symbol[(size_t)(index + (code - first))];
            index += cnt;
            first = (first + cnt) << 1;
            code <<= 1;
        }
        return -1;
    }
};

bool inflateRaw(const uint8_t* data, size_t size, std::string& out) {
    BitReader br(data, size);
    out.clear();
    out.reserve(size * 3 + 64);
    bool finalBlock = false;
    static const int lenBase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int lenExtra[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const int distBase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const int distExtra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    while (!finalBlock) {
        uint32_t f = 0, type = 0;
        if (!br.get(1, f) || !br.get(2, type)) return false;
        finalBlock = f != 0;
        if (type == 0) {
            br.align();
            size_t p = br.pos();
            if (p + 4 > size) return false;
            uint32_t len = (uint32_t)data[p] | ((uint32_t)data[p + 1] << 8);
            uint32_t nlen = (uint32_t)data[p + 2] | ((uint32_t)data[p + 3] << 8);
            if ((len ^ 0xFFFF) != nlen || p + 4 + len > size) return false;
            out.append((const char*)data + p + 4, len);
            // Continue after the stored payload within the same reader loop:
            // rebuild the bit reader at the new byte position (no recursion,
            // so crafted files with many stored blocks cannot blow the stack).
            size_t next = p + 4 + len;
            if (next >= size) return finalBlock;
            br = BitReader(data + next, size - next);
            finalBlock = false;
            continue;
        }
        Huffman lit, dist;
        if (type == 1) {
            std::vector<int> ll(288, 8);
            for (int i = 0; i < 144; ++i) ll[(size_t)i] = 8;
            for (int i = 144; i < 256; ++i) ll[(size_t)i] = 9;
            for (int i = 256; i < 280; ++i) ll[(size_t)i] = 7;
            for (int i = 280; i < 288; ++i) ll[(size_t)i] = 8;
            std::vector<int> dd(32, 5);
            if (!lit.build(ll) || !dist.build(dd)) return false;
        } else if (type == 2) {
            uint32_t hlit = 0, hdist = 0, hclen = 0;
            if (!br.get(5, hlit) || !br.get(5, hdist) || !br.get(4, hclen)) return false;
            int nlit = (int)hlit + 257;
            int ndist = (int)hdist + 1;
            int nclen = (int)hclen + 4;
            static const int order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            std::vector<int> cl(19, 0);
            for (int i = 0; i < nclen; ++i) {
                uint32_t v = 0;
                if (!br.get(3, v)) return false;
                cl[(size_t)order[i]] = (int)v;
            }
            Huffman ch;
            if (!ch.build(cl)) return false;
            std::vector<int> lengths;
            lengths.reserve((size_t)(nlit + ndist));
            while ((int)lengths.size() < nlit + ndist) {
                int sym = ch.decode(br);
                if (sym < 0) return false;
                if (sym < 16) {
                    lengths.push_back(sym);
                } else if (sym == 16) {
                    if (lengths.empty()) return false;
                    uint32_t rep = 0;
                    if (!br.get(2, rep)) return false;
                    int prev = lengths.back();
                    for (int i = 0; i < 3 + (int)rep; ++i) lengths.push_back(prev);
                } else if (sym == 17) {
                    uint32_t rep = 0;
                    if (!br.get(3, rep)) return false;
                    for (int i = 0; i < 3 + (int)rep; ++i) lengths.push_back(0);
                } else if (sym == 18) {
                    uint32_t rep = 0;
                    if (!br.get(7, rep)) return false;
                    for (int i = 0; i < 11 + (int)rep; ++i) lengths.push_back(0);
                } else {
                    return false;
                }
            }
            std::vector<int> ll(lengths.begin(), lengths.begin() + nlit);
            std::vector<int> dd(lengths.begin() + nlit, lengths.end());
            if (!lit.build(ll) || !dist.build(dd)) return false;
        } else {
            return false;
        }
        for (;;) {
            int sym = lit.decode(br);
            if (sym < 0) return false;
            if (sym < 256) {
                out.push_back((char)sym);
            } else if (sym == 256) {
                break;
            } else if (sym >= 257 && sym <= 285) {
                int li = sym - 257;
                uint32_t extra = 0;
                if (lenExtra[li] && !br.get(lenExtra[li], extra)) return false;
                int length = lenBase[li] + (int)extra;
                int dsym = dist.decode(br);
                if (dsym < 0 || dsym >= 30) return false;
                uint32_t dextra = 0;
                if (distExtra[dsym] && !br.get(distExtra[dsym], dextra)) return false;
                size_t distance = (size_t)(distBase[dsym] + (int)dextra);
                if (distance == 0 || distance > out.size()) return false;
                for (int i = 0; i < length; ++i) out.push_back(out[out.size() - distance]);
            } else {
                return false;
            }
            if (out.size() > 128u * 1024u * 1024u) return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// ZIP
// ---------------------------------------------------------------------------

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void put16(std::string& s, uint16_t v) {
    s.push_back((char)(v & 0xFF));
    s.push_back((char)((v >> 8) & 0xFF));
}
void put32(std::string& s, uint32_t v) {
    s.push_back((char)(v & 0xFF));
    s.push_back((char)((v >> 8) & 0xFF));
    s.push_back((char)((v >> 16) & 0xFF));
    s.push_back((char)((v >> 24) & 0xFF));
}
uint16_t get16(const std::string& s, size_t p) {
    if (p + 2 > s.size()) return 0;
    return (uint16_t)((uint8_t)s[p] | ((uint16_t)(uint8_t)s[p + 1] << 8));
}
uint32_t get32(const std::string& s, size_t p) {
    if (p + 4 > s.size()) return 0;
    return (uint32_t)((uint8_t)s[p] | ((uint32_t)(uint8_t)s[p + 1] << 8) |
                      ((uint32_t)(uint8_t)s[p + 2] << 16) | ((uint32_t)(uint8_t)s[p + 3] << 24));
}

struct ZipItem { std::string name; std::string data; };

std::string buildZip(const std::vector<ZipItem>& items) {
    std::string out;
    struct Rec { std::string name; uint32_t crc; uint32_t size; uint32_t offset; };
    std::vector<Rec> recs;
    for (const auto& item : items) {
        Rec r;
        r.name = item.name;
        r.size = (uint32_t)item.data.size();
        r.crc = crc32Update(0, (const uint8_t*)item.data.data(), item.data.size());
        r.offset = (uint32_t)out.size();
        put32(out, 0x04034b50);
        put16(out, 20);
        put16(out, 0x0800); // UTF-8 names
        put16(out, 0);      // stored
        put16(out, 0);      // time
        put16(out, 0x21);   // date 1980-01-01
        put32(out, r.crc);
        put32(out, r.size);
        put32(out, r.size);
        put16(out, (uint16_t)r.name.size());
        put16(out, 0);
        out += r.name;
        out += item.data;
        recs.push_back(r);
    }
    uint32_t centralStart = (uint32_t)out.size();
    for (const auto& r : recs) {
        put32(out, 0x02014b50);
        put16(out, 20);
        put16(out, 20);
        put16(out, 0x0800);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0x21);
        put32(out, r.crc);
        put32(out, r.size);
        put32(out, r.size);
        put16(out, (uint16_t)r.name.size());
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put32(out, 0);
        put32(out, r.offset);
        out += r.name;
    }
    uint32_t centralSize = (uint32_t)out.size() - centralStart;
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, (uint16_t)recs.size());
    put16(out, (uint16_t)recs.size());
    put32(out, centralSize);
    put32(out, centralStart);
    put16(out, 0);
    return out;
}

bool readZip(const std::string& zip, std::map<std::string, std::string>& files, std::wstring* error) {
    if (zip.size() < 22) { setError(error, L"Excel 文件为空或损坏。"); return false; }
    size_t eocd = std::string::npos;
    size_t start = zip.size() > 65557 ? zip.size() - 65557 : 0;
    for (size_t i = zip.size() - 22;; --i) {
        if (get32(zip, i) == 0x06054b50u) { eocd = i; break; }
        if (i == start) break;
    }
    if (eocd == std::string::npos) { setError(error, L"不是有效的 Excel 工作簿（缺少 ZIP 目录）。"); return false; }
    uint16_t count = get16(zip, eocd + 10);
    uint32_t cd = get32(zip, eocd + 16);
    size_t p = cd;
    for (uint16_t i = 0; i < count; ++i) {
        if (p + 46 > zip.size() || get32(zip, p) != 0x02014b50u) break;
        uint16_t flags = get16(zip, p + 8);
        uint16_t method = get16(zip, p + 10);
        uint32_t compSize = get32(zip, p + 20);
        uint32_t expectedCrc = get32(zip, p + 16);
        uint32_t uncompSize = get32(zip, p + 24);
        uint16_t nameLen = get16(zip, p + 28);
        uint16_t extraLen = get16(zip, p + 30);
        uint16_t commentLen = get16(zip, p + 32);
        uint32_t localOff = get32(zip, p + 42);
        if (p + 46 + nameLen > zip.size()) break;
        std::string name = zip.substr(p + 46, nameLen);
        for (char& c : name) if (c == '\\') c = '/';
        name = asciiLower(name);
        p += 46 + nameLen + extraLen + commentLen;
        if (flags & 1) continue;
        if (localOff + 30 > zip.size()) continue;
        uint16_t lname = get16(zip, localOff + 26);
        uint16_t lextra = get16(zip, localOff + 28);
        size_t dataAt = (size_t)localOff + 30 + lname + lextra;
        if (dataAt + compSize > zip.size()) continue;
        std::string raw = zip.substr(dataAt, compSize);
        std::string plain;
        if (method == 0) plain = raw;
        else if (method == 8) {
            if (!inflateRaw((const uint8_t*)raw.data(), raw.size(), plain)) {
                setError(error, L"Excel 压缩数据损坏。");
                return false;
            }
        } else {
            continue; // unsupported method (e.g. deflate64) — skip the part
        }
        // Validate against the central directory: catches truncated/garbled
        // streams that would otherwise import as a workbook with missing cells.
        if (plain.size() != (size_t)uncompSize ||
            crc32Update(0, (const uint8_t*)plain.data(), plain.size()) != expectedCrc) {
            setError(error, L"Excel 文件校验失败（CRC 或长度不匹配），文件可能已损坏。");
            return false;
        }
        files[name] = std::move(plain);
    }
    if (files.empty()) { setError(error, L"Excel 工作簿中没有可读取的内容。"); return false; }
    return true;
}

// ---------------------------------------------------------------------------
// Minimal XML helpers for XLSX worksheets
// ---------------------------------------------------------------------------

struct Tag {
    size_t start = 0;
    size_t end = 0;
    size_t contentStart = 0;
    size_t contentEnd = 0;
    bool selfClosing = false;
};

bool findTag(const std::string& s, size_t from, const std::string& name, Tag& tag) {
    size_t pos = from;
    const std::string open = "<" + name;
    while (true) {
        pos = s.find(open, pos);
        if (pos == std::string::npos) return false;
        size_t after = pos + open.size();
        if (after >= s.size()) return false;
        char c = s[after];
        if (c != '>' && c != '/' && c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            pos = after;
            continue;
        }
        size_t close = s.find('>', after);
        if (close == std::string::npos) return false;
        tag.start = pos;
        tag.end = close;
        tag.selfClosing = (close > pos && s[close - 1] == '/');
        tag.contentStart = close + 1;
        if (tag.selfClosing) {
            tag.contentEnd = tag.contentStart;
        } else {
            std::string closing = "</" + name + ">";
            size_t ce = s.find(closing, tag.contentStart);
            if (ce == std::string::npos) return false;
            tag.contentEnd = ce;
        }
        return true;
    }
}

std::vector<Tag> findTags(const std::string& s, const std::string& name) {
    std::vector<Tag> out;
    size_t pos = 0;
    Tag t;
    while (findTag(s, pos, name, t)) {
        out.push_back(t);
        pos = t.contentEnd + (t.selfClosing ? 0 : (3 + name.size()));
        if (pos <= t.start) break;
    }
    return out;
}

std::string tagText(const std::string& s, const Tag& t) {
    return s.substr(t.start, t.end - t.start + 1);
}

std::string attrValue(const std::string& tag, const std::string& name) {
    size_t p = 0;
    while ((p = tag.find(name, p)) != std::string::npos) {
        if (p > 0) {
            char prev = tag[p - 1];
            if (prev != ' ' && prev != '\t' && prev != '\r' && prev != '\n') { p += name.size(); continue; }
        }
        size_t q = p + name.size();
        while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
        if (q >= tag.size() || tag[q] != '=') { p += name.size(); continue; }
        ++q;
        while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
        if (q >= tag.size() || (tag[q] != '"' && tag[q] != '\'')) return std::string();
        char quote = tag[q++];
        size_t end = tag.find(quote, q);
        if (end == std::string::npos) return std::string();
        return xmlUnescape(tag.substr(q, end - q));
    }
    return std::string();
}

std::string inlineText(const std::string& inner) {
    std::string out;
    size_t pos = 0;
    Tag t;
    while (findTag(inner, pos, "t", t)) {
        out += xmlUnescape(inner.substr(t.contentStart, t.contentEnd - t.contentStart));
        pos = t.contentEnd + 4;
    }
    return out;
}

int columnIndex(const std::string& ref) {
    unsigned long long col = 0;
    for (char c : ref) {
        if (c >= 'A' && c <= 'Z') col = col * 26 + (unsigned long long)(c - 'A' + 1);
        else if (c >= 'a' && c <= 'z') col = col * 26 + (unsigned long long)(c - 'a' + 1);
        else break;
        if (col > 1024) return -1; // bound the per-row allocation
    }
    return col > 0 && col <= 16384 ? (int)(col - 1) : -1;
}

std::wstring cellText(const std::string& sheet, const Tag& cell, const std::string& cellInner,
                      const std::vector<std::string>& shared) {
    std::string type = attrValue(tagText(sheet, cell), "t");
    if (type == "inlineStr" || type == "str") {
        if (type == "str") {
            Tag v;
            if (findTag(cellInner, 0, "v", v)) return utf8ToWide(xmlUnescape(cellInner.substr(v.contentStart, v.contentEnd - v.contentStart)));
            return L"";
        }
        return utf8ToWide(xmlUnescape(inlineText(cellInner)));
    }
    Tag v;
    if (!findTag(cellInner, 0, "v", v)) return L"";
    std::string value = xmlUnescape(cellInner.substr(v.contentStart, v.contentEnd - v.contentStart));
    if (type == "s") {
        long idx = std::strtol(value.c_str(), nullptr, 10);
        if (idx >= 0 && idx < (long)shared.size()) return utf8ToWide(shared[(size_t)idx]);
        return L"";
    }
    return utf8ToWide(value);
}

std::vector<std::vector<std::wstring>> parseSheet(const std::string& xml, const std::vector<std::string>& shared) {
    std::vector<std::vector<std::wstring>> rows;
    size_t pos = 0;
    Tag row;
    while (findTag(xml, pos, "row", row)) {
        std::vector<std::wstring> values;
        size_t cpos = 0;
        Tag cell;
        int nextCol = 0;
        std::string rowXml = xml.substr(row.contentStart, row.contentEnd - row.contentStart);
        while (findTag(rowXml, cpos, "c", cell)) {
            std::string cellTag = rowXml.substr(cell.start, cell.end - cell.start + 1);
            std::string ref = attrValue(cellTag, "r");
            int col = ref.empty() ? nextCol : columnIndex(ref);
            if (col < 0 || col > 1023) col = nextCol;
            std::string inner = rowXml.substr(cell.contentStart, cell.contentEnd - cell.contentStart);
            std::wstring value = cellText(rowXml, cell, inner, shared);
            if ((int)values.size() <= col) values.resize((size_t)col + 1);
            values[(size_t)col] = value;
            nextCol = col + 1;
            cpos = cell.contentEnd + (cell.selfClosing ? 0 : 4);
            if (cpos <= cell.start) break;
        }
        if (!values.empty()) rows.push_back(values);
        pos = row.contentEnd + (row.selfClosing ? 0 : 6);
    }
    return rows;
}

std::vector<std::string> parseSharedStrings(const std::string& xml) {
    std::vector<std::string> out;
    for (const auto& si : findTags(xml, "si")) {
        std::string inner = xml.substr(si.contentStart, si.contentEnd - si.contentStart);
        out.push_back(inlineText(inner));
    }
    return out;
}

std::string normalizeTarget(const std::string& target) {
    std::string t = target;
    if (!t.empty() && t[0] == '/') t.erase(t.begin());
    if (t.rfind("xl/", 0) != 0) t = "xl/" + t;
    for (char& c : t) if (c == '\\') c = '/';
    return asciiLower(t);
}

struct WorkbookInfo {
    std::map<std::wstring, std::string> sheetPath;
    std::vector<std::string> shared;
};

bool readWorkbook(const std::map<std::string, std::string>& files, WorkbookInfo& info, std::wstring* error) {
    auto wbIt = files.find("xl/workbook.xml");
    if (wbIt == files.end()) { setError(error, L"Excel 工作簿缺少 workbook.xml。"); return false; }
    auto relIt = files.find("xl/_rels/workbook.xml.rels");
    std::map<std::string, std::string> rels;
    if (relIt != files.end()) {
        for (const auto& t : findTags(relIt->second, "Relationship")) {
            std::string tag = relIt->second.substr(t.start, t.end - t.start + 1);
            std::string id = attrValue(tag, "Id");
            std::string target = attrValue(tag, "Target");
            if (!id.empty() && !target.empty()) rels[id] = normalizeTarget(target);
        }
    }
    for (const auto& t : findTags(wbIt->second, "sheet")) {
        std::string tag = wbIt->second.substr(t.start, t.end - t.start + 1);
        std::string name = attrValue(tag, "name");
        std::string rid = attrValue(tag, "r:id");
        if (rid.empty()) rid = attrValue(tag, "id");
        if (name.empty() || rid.empty()) continue;
        auto it = rels.find(rid);
        if (it != rels.end()) info.sheetPath[utf8ToWide(name)] = it->second;
    }
    auto ssIt = files.find("xl/sharedstrings.xml");
    if (ssIt != files.end()) info.shared = parseSharedStrings(ssIt->second);
    return true;
}

std::vector<std::vector<std::wstring>> sheetRows(const std::map<std::string, std::string>& files,
                                                 const WorkbookInfo& info, const std::wstring& name) {
    auto it = info.sheetPath.find(name);
    if (it == info.sheetPath.end()) return {};
    auto fit = files.find(it->second);
    if (fit == files.end()) return {};
    return parseSheet(fit->second, info.shared);
}

// ---------------------------------------------------------------------------
// Export
// ---------------------------------------------------------------------------

std::string colName(int col) {
    std::string s;
    ++col;
    while (col > 0) {
        int r = (col - 1) % 26;
        s.insert(s.begin(), (char)('A' + r));
        col = (col - 1) / 26;
    }
    return s;
}

std::string cellXml(const std::string& ref, const std::wstring& value, bool header) {
    std::string v = xmlEscapeW(value);
    return "<c r=\"" + ref + "\" t=\"inlineStr\" s=\"" + (header ? "1" : "0") + "\"><is><t xml:space=\"preserve\">" + v + "</t></is></c>";
}

std::string sheetXml(const std::vector<std::wstring>& headers,
                     const std::vector<std::vector<std::wstring>>& rows,
                     const std::vector<int>& widths) {
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    x += "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">";
    x += "<sheetViews><sheetView workbookViewId=\"0\"><pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews>";
    x += "<cols>";
    for (size_t i = 0; i < widths.size(); ++i) {
        x += "<col min=\"" + std::to_string(i + 1) + "\" max=\"" + std::to_string(i + 1) +
             "\" width=\"" + std::to_string(widths[i]) + "\" customWidth=\"1\"/>";
    }
    x += "</cols><sheetData>";
    x += "<row r=\"1\">";
    for (size_t c = 0; c < headers.size(); ++c) x += cellXml(colName((int)c) + "1", headers[c], true);
    x += "</row>";
    for (size_t r = 0; r < rows.size(); ++r) {
        x += "<row r=\"" + std::to_string(r + 2) + "\">";
        for (size_t c = 0; c < headers.size(); ++c) {
            std::wstring v = c < rows[r].size() ? rows[r][c] : L"";
            x += cellXml(colName((int)c) + std::to_string(r + 2), v, false);
        }
        x += "</row>";
    }
    x += "</sheetData>";
    if (!headers.empty()) {
        x += "<autoFilter ref=\"A1:" + colName((int)headers.size() - 1) + "1\"/>";
    }
    x += "</worksheet>";
    return x;
}

struct Sheet {
    std::wstring name;
    std::vector<std::wstring> headers;
    std::vector<std::vector<std::wstring>> rows;
    std::vector<int> widths;
};

std::string boolText(bool v) { return v ? "是" : "否"; }
std::string intText(int v) { return std::to_string(v); }

bool exportSheetSet(const Project& p, std::vector<Sheet>& sheets) {
    Sheet settings;
    settings.name = L"模型设置";
    settings.headers = {L"属性", L"值"};
    settings.widths = {22, 48};
    std::wstring dbList;
    for (const auto& d : p.databases) {
        if (!dbList.empty()) dbList += L",";
        dbList += d;
    }
    settings.rows = {
        {L"模型名称", p.name},
        {L"模型说明", p.description},
        {L"数据库", dbList.empty() ? p.database : dbList},
        {L"Schema", p.schema},
        {L"存储根路径", p.rootPath},
        {L"作者", p.author},
        {L"模型级别", levelId(p.level)},
    };
    sheets.push_back(settings);

    Sheet regions;
    regions.name = L"区域";
    regions.headers = {L"区域名称", L"分层编码", L"识别色"};
    regions.widths = {24, 16, 14};
    for (const auto& r : p.regions) regions.rows.push_back({r.name, r.layer, r.color});
    sheets.push_back(regions);

    Sheet entities;
    entities.name = L"实体";
    entities.headers = {L"区域", L"实体名称", L"物理表名", L"数据库", L"业务说明", L"卡片背景", L"字体色", L"X", L"Y",
                        L"分区启用", L"分区字段", L"日期格式", L"存储格式", L"分区路径"};
    entities.widths = {18, 24, 24, 18, 34, 14, 14, 8, 8, 10, 12, 14, 12, 42};
    for (const auto& e : p.entities) {
        const Region* r = findRegion(p, e.regionId);
        bool part = e.partition.enabled;
        entities.rows.push_back({
            r ? r->name : L"", e.name, e.table, entityDatabaseName(p, e), e.comment, e.cardColor, e.fontColor,
            utf8ToWide(intText(e.x)), utf8ToWide(intText(e.y)),
            utf8ToWide(boolText(part)), part ? e.partition.field : L"", part ? e.partition.format : L"",
            part ? e.partition.storage : L"", part ? e.partition.path : L"",
        });
    }
    sheets.push_back(entities);

    Sheet fields;
    fields.name = L"字段";
    fields.headers = {L"区域", L"实体", L"物理表名", L"逻辑名称", L"物理字段", L"数据类型", L"原生类型",
                      L"字段颜色", L"长度", L"精度", L"小数位", L"主键", L"非空", L"自增", L"默认值", L"注释"};
    fields.widths = {16, 22, 24, 22, 20, 22, 18, 14, 8, 8, 8, 8, 8, 8, 18, 32};
    for (const auto& e : p.entities) {
        const Region* r = findRegion(p, e.regionId);
        for (const auto& c : e.columns) {
            fields.rows.push_back({
                r ? r->name : L"", e.name, e.table, c.name, c.code, columnCardType(c), c.nativeType, c.color,
                utf8ToWide(intText(c.length)), utf8ToWide(intText(c.precision)), utf8ToWide(intText(c.scale)),
                utf8ToWide(boolText(c.pk)), utf8ToWide(boolText(c.notNull)), utf8ToWide(boolText(c.autoInc)),
                c.defaultValue, c.comment,
            });
        }
    }
    sheets.push_back(fields);

    Sheet relations;
    relations.name = L"关系";
    relations.headers = {L"源区域", L"源实体", L"目标区域", L"目标实体", L"关系名称", L"基数", L"生成外键"};
    relations.widths = {16, 22, 16, 22, 24, 12, 12};
    for (const auto& rel : p.relations) {
        const Entity* a = findEntity(p, rel.sourceId);
        const Entity* b = findEntity(p, rel.targetId);
        const Region* ra = a ? findRegion(p, a->regionId) : nullptr;
        const Region* rb = b ? findRegion(p, b->regionId) : nullptr;
        relations.rows.push_back({
            ra ? ra->name : L"", a ? a->name : L"", rb ? rb->name : L"", b ? b->name : L"",
            rel.name, cardinalityShort(rel.cardinality), utf8ToWide(boolText(rel.generateFk)),
        });
    }
    sheets.push_back(relations);

    Sheet roots;
    roots.name = L"词根";
    roots.headers = {L"词根", L"缩写", L"分类", L"说明"};
    roots.widths = {20, 16, 18, 40};
    for (const auto& r : p.roots) roots.rows.push_back({r.term, r.abbr, r.category, r.description});
    sheets.push_back(roots);
    return true;
}

} // namespace

bool exportModelXlsx(const std::wstring& path, const Project& project, std::wstring* error) {
    std::vector<Sheet> sheets;
    exportSheetSet(project, sheets);
    std::vector<ZipItem> files;

    std::string types = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    types += "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">";
    types += "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>";
    types += "<Default Extension=\"xml\" ContentType=\"application/xml\"/>";
    types += "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>";
    types += "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>";
    for (size_t i = 0; i < sheets.size(); ++i) {
        types += "<Override PartName=\"/xl/worksheets/sheet" + std::to_string(i + 1) +
                 ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
    }
    types += "</Types>";
    files.push_back({"[Content_Types].xml", types});

    std::string rels = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    rels += "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    rels += "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>";
    rels += "</Relationships>";
    files.push_back({"_rels/.rels", rels});

    std::string wb = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    wb += "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">";
    wb += "<workbookPr/><bookViews><workbookView/></bookViews><sheets>";
    for (size_t i = 0; i < sheets.size(); ++i) {
        wb += "<sheet name=\"" + xmlEscapeW(sheets[i].name) + "\" sheetId=\"" + std::to_string(i + 1) +
              "\" r:id=\"rId" + std::to_string(i + 1) + "\"/>";
    }
    wb += "</sheets><calcPr calcId=\"0\"/></workbook>";
    files.push_back({"xl/workbook.xml", wb});

    std::string wbRels = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    wbRels += "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    for (size_t i = 0; i < sheets.size(); ++i) {
        wbRels += "<Relationship Id=\"rId" + std::to_string(i + 1) +
                  "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet" +
                  std::to_string(i + 1) + ".xml\"/>";
    }
    wbRels += "<Relationship Id=\"rId" + std::to_string(sheets.size() + 1) +
              "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>";
    wbRels += "</Relationships>";
    files.push_back({"xl/_rels/workbook.xml.rels", wbRels});

    std::string styles = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    styles += "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">";
    styles += "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Cascadia Code\"/></font><font><b/><sz val=\"11\"/><name val=\"Cascadia Code\"/></font></fonts>";
    styles += "<fills count=\"3\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill><fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFEDF1FF\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>";
    styles += "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>";
    styles += "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>";
    styles += "<cellXfs count=\"2\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/><xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\"/></cellXfs>";
    styles += "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>";
    files.push_back({"xl/styles.xml", styles});

    for (size_t i = 0; i < sheets.size(); ++i) {
        files.push_back({"xl/worksheets/sheet" + std::to_string(i + 1) + ".xml",
                         sheetXml(sheets[i].headers, sheets[i].rows, sheets[i].widths)});
    }
    std::string zip = buildZip(files);
    if (!writeFileBytesAtomic(path, zip, error)) {
        if (error && error->empty()) *error = L"无法写入 Excel 文件。";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Import
// ---------------------------------------------------------------------------

namespace {

struct Table {
    std::vector<std::wstring> headers;
    std::vector<std::vector<std::wstring>> rows;
    int col(const std::wstring& name) const {
        for (size_t i = 0; i < headers.size(); ++i) if (headers[i] == name) return (int)i;
        return -1;
    }
    std::wstring get(const std::vector<std::wstring>& row, int col) const {
        if (col < 0 || col >= (int)row.size()) return L"";
        return trim(row[(size_t)col]);
    }
};

Table loadTable(const std::map<std::string, std::string>& files, const WorkbookInfo& info, const std::wstring& name) {
    Table t;
    auto rows = sheetRows(files, info, name);
    if (rows.empty()) return t;
    t.headers = rows[0];
    for (size_t i = 1; i < rows.size(); ++i) t.rows.push_back(rows[i]);
    return t;
}

bool parseBool(const std::wstring& v) {
    std::wstring s = lower(trim(v));
    return s == L"是" || s == L"true" || s == L"1" || s == L"yes" || s == L"y" || s == L"启用";
}

int parseInt(const std::wstring& v, int fallback) {
    std::wstring s = trim(v);
    if (s.empty()) return fallback;
    wchar_t* end = nullptr;
    errno = 0;
    long parsed = std::wcstol(s.c_str(), &end, 10);
    if (errno != 0 || end == s.c_str() || *end != L'\0') return fallback;
    if (parsed < INT_MIN || parsed > INT_MAX) return fallback;
    return (int)parsed;
}

std::wstring normalizeType(const std::wstring& text) {
    std::wstring t = lower(trim(text));
    for (const auto& opt : typeOptions()) {
        if (lower(opt.id) == t || lower(opt.label) == t) return opt.id;
    }
    if (t == L"timestamp") return L"datetime";
    if (t == L"numeric") return L"decimal";
    if (t == L"integer") return L"int";
    if (t == L"string") return L"varchar";
    return L"varchar";
}

Cardinality parseCardinalityText(const std::wstring& text) {
    std::wstring t = lower(trim(text));
    if (t == L"1:1" || t == L"一对一" || t == L"one-to-one") return Cardinality::OneToOne;
    if (t == L"n:m" || t == L"m:n" || t == L"多对多" || t == L"many-to-many") return Cardinality::ManyToMany;
    return Cardinality::OneToMany;
}

std::wstring safeColor(const std::wstring& color, size_t idx) {
    if (color.size() == 7 && color[0] == L'#') return color;
    const auto& palette = regionPalette();
    return palette[idx % palette.size()].color;
}

std::wstring fileNameBase(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos) name = name.substr(0, dot);
    return name.empty() ? L"导入模型" : name;
}

} // namespace

bool importModelXlsx(const std::wstring& path, Project& project, std::wstring* error,
                     ImportProgress progress) {
    std::string bytes;
    if (!readFileBytes(path, bytes, error)) return false;
    std::map<std::string, std::string> files;
    if (!readZip(bytes, files, error)) return false;
    WorkbookInfo info;
    if (!readWorkbook(files, info, error)) return false;

    Table settings = loadTable(files, info, L"模型设置");
    Table regions = loadTable(files, info, L"区域");
    Table entities = loadTable(files, info, L"实体");
    Table fields = loadTable(files, info, L"字段");
    Table relations = loadTable(files, info, L"关系");
    Table roots = loadTable(files, info, L"词根");
    if (progress) progress(10, L"解析工作表");

    if (regions.rows.empty() && entities.rows.empty() && fields.rows.empty()) {
        setError(error, L"Excel 中没有可导入的模型数据。");
        return false;
    }

    Project p = createBlankProject();
    p.regions.clear();
    p.entities.clear();
    p.relations.clear();
    p.roots = defaultWordRoots();
    p.name = fileNameBase(path);
    p.databases.clear();
    p.database = L"PostgreSQL";
    auto splitDatabaseList = [](const std::wstring& text) {
        std::vector<std::wstring> out;
        std::wstring cur;
        for (wchar_t c : text) {
            if (c == L',' || c == L';' || c == L'，' || c == L'；') {
                std::wstring t = trim(cur);
                if (!t.empty()) out.push_back(t);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        std::wstring t = trim(cur);
        if (!t.empty()) out.push_back(t);
        return out;
    };

    if (!settings.rows.empty()) {
        int keyCol = settings.col(L"属性");
        int valCol = settings.col(L"值");
        for (const auto& row : settings.rows) {
            std::wstring key = settings.get(row, keyCol);
            std::wstring val = settings.get(row, valCol);
            if (key == L"模型名称" && !val.empty()) p.name = val;
            else if (key == L"模型说明") p.description = val;
            else if (key == L"数据库" && !val.empty()) {
                p.databases = splitDatabaseList(val);
                if (!p.databases.empty()) p.database = p.databases.front();
            }
            else if (key == L"Schema" && !val.empty()) p.schema = val;
            else if (key == L"存储根路径" && !val.empty()) p.rootPath = val;
            else if (key == L"作者") p.author = val;
            else if (key == L"模型级别") p.level = parseLevel(val);
        }
    }

    if (!roots.rows.empty()) {
        p.roots.clear();
        int termCol = roots.col(L"词根");
        int abbrCol = roots.col(L"缩写");
        int catCol = roots.col(L"分类");
        int descCol = roots.col(L"说明");
        int ri = 0;
        for (const auto& row : roots.rows) {
            std::wstring term = roots.get(row, termCol);
            if (term.empty()) continue;
            WordRoot r;
            r.id = L"wr_imp_" + std::to_wstring(++ri);
            r.term = term;
            r.abbr = roots.get(row, abbrCol);
            r.category = roots.get(row, catCol);
            r.description = roots.get(row, descCol);
            p.roots.push_back(r);
        }
        if (p.roots.empty()) p.roots = defaultWordRoots();
    }

    if (!regions.rows.empty()) {
        int nameCol = regions.col(L"区域名称");
        int layerCol = regions.col(L"分层编码");
        int colorCol = regions.col(L"识别色");
        int ri = 0;
        for (const auto& row : regions.rows) {
            std::wstring name = regions.get(row, nameCol);
            if (name.empty()) continue;
            Region r;
            r.id = L"r_imp_" + std::to_wstring(++ri);
            r.name = name;
            r.layer = upper(regions.get(row, layerCol));
            if (r.layer.empty()) r.layer = L"AREA";
            r.color = safeColor(regions.get(row, colorCol), p.regions.size());
            p.regions.push_back(r);
        }
    }

    if (progress) progress(25, L"载入区域");
    auto findOrCreateRegion = [&](const std::wstring& name, const std::wstring& layer) -> Region* {
        for (auto& r : p.regions) if (r.name == name) return &r;
        Region r;
        r.id = L"r_imp_" + std::to_wstring(p.regions.size() + 1);
        r.name = name.empty() ? L"导入区域" : name;
        r.layer = layer.empty() ? L"AREA" : upper(layer);
        r.color = safeColor(L"", p.regions.size());
        p.regions.push_back(r);
        return &p.regions.back();
    };

    int entityCol = entities.col(L"实体名称");
    if (entityCol < 0) {
        setError(error, L"Excel 缺少“实体名称”列，无法导入。请使用本程序导出的模板。");
        return false;
    }
    int regionCol = entities.col(L"区域");
    int tableCol = entities.col(L"物理表名");
    int databaseCol = entities.col(L"数据库");
    int commentCol = entities.col(L"业务说明");
    int cardColorCol = entities.col(L"卡片背景");
    int fontColorCol = entities.col(L"字体色");
    int xCol = entities.col(L"X");
    int yCol = entities.col(L"Y");
    int partOnCol = entities.col(L"分区启用");
    int partFieldCol = entities.col(L"分区字段");
    int partFormatCol = entities.col(L"日期格式");
    int partStorageCol = entities.col(L"存储格式");
    int partPathCol = entities.col(L"分区路径");
    int ei = 0;
    size_t entityRow = 0;
    std::set<std::wstring> seenEntityKeys;
    for (const auto& row : entities.rows) {
        ++entityRow;
        if (progress && (entityRow == 1 || entityRow % 25 == 0))
            progress(25 + (int)(25 * entityRow / std::max<size_t>(1, entities.rows.size())), L"载入实体");
        std::wstring name = entities.get(row, entityCol);
        if (name.empty()) continue;
        std::wstring regionName = entities.get(row, regionCol);
        // Duplicate (region, name) pairs cannot be joined back unambiguously by
        // the later field/relation sheets; refuse instead of silently merging.
        if (!seenEntityKeys.insert(regionName + L"\x1f" + name).second) {
            setError(error, L"Excel 中实体名称重复（区域：" + regionName + L"，实体：" + name +
                                L"），请先重命名后再导入。");
            return false;
        }
        Region* region = findOrCreateRegion(regionName, L"");
        Entity e;
        e.id = L"e_imp_" + std::to_wstring(++ei);
        e.regionId = region->id;
        e.name = name;
        e.table = entities.get(row, tableCol);
        if (e.table.empty()) e.table = suggestTableName(name, region, p.roots);
        e.database = entities.get(row, databaseCol);
        e.comment = entities.get(row, commentCol);
        e.cardColor = entities.get(row, cardColorCol);
        e.fontColor = entities.get(row, fontColorCol);
        e.x = std::max(0, parseInt(entities.get(row, xCol), 40 + (ei - 1) * 40));
        e.y = std::max(0, parseInt(entities.get(row, yCol), 40 + (ei - 1) * 40));
        e.partition.enabled = parseBool(entities.get(row, partOnCol));
        if (e.partition.enabled) {
            e.partition.field = entities.get(row, partFieldCol);
            e.partition.format = entities.get(row, partFormatCol);
            e.partition.storage = entities.get(row, partStorageCol);
            e.partition.path = entities.get(row, partPathCol);
        }
        if (e.partition.field.empty()) e.partition.field = L"dt";
        if (e.partition.format.empty()) e.partition.format = L"yyyyMMdd";
        if (e.partition.storage.empty()) e.partition.storage = L"PARQUET";
        if (e.partition.path.empty()) e.partition.path = L"/data/warehouse/${layer}/${table}";
        p.entities.push_back(e);
    }

    auto findEntityByName = [&](const std::wstring& regionName, const std::wstring& name) -> Entity* {
        for (auto& e : p.entities) {
            if (e.name != name) continue;
            const Region* r = findRegion(p, e.regionId);
            if (!r) continue;
            if (regionName.empty() || r->name == regionName) return &e;
        }
        return nullptr;
    };

    int fRegionCol = fields.col(L"区域");
    int fEntityCol = fields.col(L"实体");
    int fNameCol = fields.col(L"逻辑名称");
    if (fEntityCol < 0 || fNameCol < 0) {
        setError(error, L"Excel 字段表缺少“实体”或“逻辑名称”列，无法导入。");
        return false;
    }
    int fCodeCol = fields.col(L"物理字段");
    int fTypeCol = fields.col(L"数据类型");
    int fNativeCol = fields.col(L"原生类型");
    int fColorCol = fields.col(L"字段颜色");
    int fLenCol = fields.col(L"长度");
    int fPrecCol = fields.col(L"精度");
    int fScaleCol = fields.col(L"小数位");
    int fPkCol = fields.col(L"主键");
    int fNotNullCol = fields.col(L"非空");
    int fAutoCol = fields.col(L"自增");
    int fDefaultCol = fields.col(L"默认值");
    int fCommentCol = fields.col(L"注释");
    int ci = 0;
    size_t fieldRow = 0;
    for (const auto& row : fields.rows) {
        ++fieldRow;
        if (progress && (fieldRow == 1 || fieldRow % 50 == 0))
            progress(50 + (int)(40 * fieldRow / std::max<size_t>(1, fields.rows.size())), L"载入字段");
        std::wstring entityName = fields.get(row, fEntityCol);
        if (entityName.empty()) continue;
        Entity* e = findEntityByName(fields.get(row, fRegionCol), entityName);
        if (!e) continue;
        Column c;
        c.id = L"c_imp_" + std::to_wstring(++ci);
        c.name = fields.get(row, fNameCol);
        if (c.name.empty()) c.name = L"新字段";
        c.code = fields.get(row, fCodeCol);
        if (c.code.empty()) c.code = generateCode(c.name, p.roots);
        std::wstring typeSpec = fields.get(row, fTypeCol);
        std::wstring typeBase = typeSpec;
        std::wstring typeParams;
        size_t lp = typeSpec.find(L'(');
        if (lp != std::wstring::npos) {
            size_t rp = typeSpec.find(L')', lp + 1);
            typeBase = typeSpec.substr(0, lp);
            typeParams = typeSpec.substr(lp + 1, rp == std::wstring::npos ? std::wstring::npos : rp - lp - 1);
        }
        c.logicalType = normalizeType(typeBase);
        c.nativeType = fields.get(row, fNativeCol);
        c.color = fields.get(row, fColorCol);
        int parsedLen = 0, parsedPrec = 0, parsedScale = 0;
        if (!typeParams.empty()) {
            size_t comma = typeParams.find(L',');
            if (comma == std::wstring::npos) parsedLen = std::max(1, parseInt(typeParams, 128));
            else {
                parsedPrec = std::max(1, parseInt(typeParams.substr(0, comma), 18));
                parsedScale = std::max(0, parseInt(typeParams.substr(comma + 1), 2));
            }
        }
        c.length = std::max(1, fLenCol >= 0 ? parseInt(fields.get(row, fLenCol), parsedLen ? parsedLen : 128)
                                            : (parsedLen ? parsedLen : 128));
        c.precision = std::max(1, fPrecCol >= 0 ? parseInt(fields.get(row, fPrecCol), parsedPrec ? parsedPrec : 18)
                                                : (parsedPrec ? parsedPrec : 18));
        c.scale = std::max(0, fScaleCol >= 0 ? parseInt(fields.get(row, fScaleCol), parsedScale)
                                             : parsedScale);
        c.pk = parseBool(fields.get(row, fPkCol));
        c.notNull = parseBool(fields.get(row, fNotNullCol)) || c.pk;
        c.autoInc = parseBool(fields.get(row, fAutoCol));
        c.defaultValue = fields.get(row, fDefaultCol);
        c.comment = fields.get(row, fCommentCol);
        e->columns.push_back(c);
    }

    int rsRegionCol = relations.col(L"源区域");
    int rsEntityCol = relations.col(L"源实体");
    int rtRegionCol = relations.col(L"目标区域");
    int rtEntityCol = relations.col(L"目标实体");
    int rNameCol = relations.col(L"关系名称");
    int rCardCol = relations.col(L"基数");
    int rFkCol = relations.col(L"生成外键");
    int reli = 0;
    for (const auto& row : relations.rows) {
        Entity* a = findEntityByName(relations.get(row, rsRegionCol), relations.get(row, rsEntityCol));
        Entity* b = findEntityByName(relations.get(row, rtRegionCol), relations.get(row, rtEntityCol));
        if (!a || !b || a == b) continue;
        Relation r;
        r.id = L"rel_imp_" + std::to_wstring(++reli);
        r.sourceId = a->id;
        r.targetId = b->id;
        r.name = relations.get(row, rNameCol);
        if (r.name.empty()) r.name = a->name + L" - " + b->name;
        r.cardinality = parseCardinalityText(relations.get(row, rCardCol));
        r.generateFk = relations.col(L"生成外键") < 0 ? true : parseBool(relations.get(row, rFkCol));
        p.relations.push_back(r);
    }

    for (auto& e : p.entities) {
        if (e.columns.empty()) {
            Column c;
            c.id = L"c_imp_" + std::to_wstring(++ci);
            c.name = L"主键";
            c.code = L"id";
            c.logicalType = L"bigint";
            c.pk = true;
            c.notNull = true;
            e.columns.push_back(c);
        }
    }

    normalizeProject(p);
    if (progress) progress(100, L"完成");
    project = std::move(p);
    return true;
}

} // namespace dm
