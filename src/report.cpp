#include "report.h"
#include "ddl.h"
#include "util.h"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace dm {
namespace {

constexpr int kPageW = 1240;
constexpr int kPageH = 1754;
constexpr int kContentBottom = 1650;

Gdiplus::Color rgbc(BYTE r, BYTE g, BYTE b) { return Gdiplus::Color(255, r, g, b); }

struct Page {
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    std::unique_ptr<Gdiplus::Graphics> graphics;
};

struct Fonts {
    std::unique_ptr<Gdiplus::FontFamily> family;
    std::unique_ptr<Gdiplus::Font> title;
    std::unique_ptr<Gdiplus::Font> h1;
    std::unique_ptr<Gdiplus::Font> h2;
    std::unique_ptr<Gdiplus::Font> body;
    std::unique_ptr<Gdiplus::Font> smallFont;
    std::unique_ptr<Gdiplus::Font> mono;
    std::unique_ptr<Gdiplus::Font> boldBody;
};

std::unique_ptr<Gdiplus::Font> makeFont(Gdiplus::FontFamily* family, float px, int style) {
    return std::make_unique<Gdiplus::Font>(family, px, style, Gdiplus::UnitPixel);
}

class ReportBuilder {
public:
    explicit ReportBuilder(const Project& p) : project_(p) {
        fonts_.family = std::make_unique<Gdiplus::FontFamily>(L"Cascadia Code");
        if (!fonts_.family->IsAvailable()) {
            fonts_.family = std::make_unique<Gdiplus::FontFamily>(L"Consolas");
        }
        if (!fonts_.family->IsAvailable()) {
            fonts_.family.reset((Gdiplus::FontFamily*)Gdiplus::FontFamily::GenericMonospace()->Clone());
        }
        fonts_.title = makeFont(fonts_.family.get(), 38, Gdiplus::FontStyleBold);
        fonts_.h1 = makeFont(fonts_.family.get(), 24, Gdiplus::FontStyleBold);
        fonts_.h2 = makeFont(fonts_.family.get(), 19, Gdiplus::FontStyleBold);
        fonts_.body = makeFont(fonts_.family.get(), 15, Gdiplus::FontStyleRegular);
        fonts_.smallFont = makeFont(fonts_.family.get(), 12, Gdiplus::FontStyleRegular);
        fonts_.boldBody = makeFont(fonts_.family.get(), 15, Gdiplus::FontStyleBold);
        fonts_.mono = makeFont(fonts_.family.get(), 13, Gdiplus::FontStyleRegular);
        startFirstPage();
    }

    bool build(std::string& pdf, std::wstring* error) {
        for (const auto& region : project_.regions) {
            ensure(80);
            drawRegion(region);
        }
        if (project_.regions.empty()) {
            ensure(60);
            drawTextOn(pages_.back()->graphics.get(), L"当前模型没有区域。", *fonts_.body,
                       Gdiplus::RectF(90, (float)y_, 1000, 30), rgbc(90, 100, 115));
        }
        for (size_t i = 0; i < pages_.size(); ++i) {
            auto* g = pages_[i]->graphics.get();
            if (!g) continue;
            Gdiplus::Pen line(rgbc(220, 226, 236), 1.0f);
            g->DrawLine(&line, 90.0f, 1680.0f, 1150.0f, 1680.0f);
            std::wstring footer = L"Data Model Management Tool  ·  " + project_.name +
                L"  ·  第 " + std::to_wstring(i + 1) + L" / " + std::to_wstring(pages_.size()) + L" 页";
            drawTextOn(g, footer, *fonts_.smallFont, Gdiplus::RectF(90, 1694, 1060, 22), rgbc(130, 140, 155),
                       Gdiplus::StringAlignmentFar);
        }
        std::vector<std::string> images;
        for (auto& page : pages_) {
            page->graphics.reset();
            std::string jpeg;
            if (!encodeJpeg(*page->bitmap, jpeg)) {
                if (error) *error = L"生成报告页面图像失败。";
                return false;
            }
            images.push_back(std::move(jpeg));
        }
        pdf = buildPdf(images);
        return !pdf.empty();
    }

private:
    void startFirstPage() {
        newPage(true);
        auto* g = pages_.back()->graphics.get();
        drawTextOn(g, L"Data Model Management Tool", *fonts_.title, Gdiplus::RectF(90, 80, 1050, 52), rgbc(24, 36, 52));
        drawTextOn(g, L"数据模型报告", *fonts_.h1, Gdiplus::RectF(92, 138, 1050, 34), rgbc(62, 99, 221));
        drawTextOn(g, project_.name, *fonts_.h1, Gdiplus::RectF(90, 206, 1050, 36), rgbc(24, 36, 52));
        drawTextOn(g, L"数据库  " + dbDisplayName(project_.database) + L"     Schema  " +
                       (project_.schema.empty() ? L"-" : project_.schema) + L"     作者  " +
                       (project_.author.empty() ? L"-" : project_.author),
                   *fonts_.body, Gdiplus::RectF(90, 250, 1050, 28), rgbc(90, 100, 115));
        drawTextOn(g, L"生成时间  " + nowLocalString(), *fonts_.smallFont,
                   Gdiplus::RectF(90, 282, 1050, 24), rgbc(130, 140, 155));
        Gdiplus::Pen line(rgbc(220, 226, 236), 1.0f);
        g->DrawLine(&line, 90.0f, 322.0f, 1150.0f, 322.0f);

        int entityCount = (int)project_.entities.size();
        int fieldCount = 0;
        for (const auto& e : project_.entities) fieldCount += (int)e.columns.size();
        int stats[] = { (int)project_.regions.size(), entityCount, (int)project_.relations.size(), fieldCount };
        const wchar_t* labels[] = { L"区域", L"实体", L"关系", L"字段" };
        for (int i = 0; i < 4; ++i) {
            float x = 90.0f + i * 260.0f;
            fill(g, Gdiplus::RectF(x, 348, 240, 82), rgbc(246, 248, 252), 12.0f);
            drawTextOn(g, std::to_wstring(stats[i]), *fonts_.h1, Gdiplus::RectF(x + 18, 356, 200, 34), rgbc(62, 99, 221));
            drawTextOn(g, labels[i], *fonts_.smallFont, Gdiplus::RectF(x + 20, 394, 200, 22), rgbc(120, 130, 145));
        }
        y_ = 470;
    }

    void newPage(bool first) {
        auto bmp = std::make_unique<Gdiplus::Bitmap>(kPageW, kPageH, PixelFormat24bppRGB);
        auto g = std::make_unique<Gdiplus::Graphics>(bmp.get());
        g->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g->SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::SolidBrush white(rgbc(255, 255, 255));
        g->FillRectangle(&white, 0, 0, kPageW, kPageH);
        auto page = std::make_unique<Page>();
        page->bitmap = std::move(bmp);
        page->graphics = std::move(g);
        pages_.push_back(std::move(page));
        if (!first) {
            auto* gg = pages_.back()->graphics.get();
            drawTextOn(gg, L"Data Model Management Tool  ·  " + project_.name, *fonts_.boldBody,
                       Gdiplus::RectF(90, 62, 1050, 26), rgbc(24, 36, 52));
            Gdiplus::Pen line(rgbc(220, 226, 236), 1.0f);
            gg->DrawLine(&line, 90.0f, 104.0f, 1150.0f, 104.0f);
            y_ = 132;
        }
    }

    void finishPageAndStart() {
        newPage(false);
    }

    void ensure(int height) {
        if (y_ + height > kContentBottom) finishPageAndStart();
    }

    static void fill(Gdiplus::Graphics* g, const Gdiplus::RectF& r, const Gdiplus::Color& c, float radius = 0) {
        Gdiplus::SolidBrush b(c);
        if (radius <= 0) {
            g->FillRectangle(&b, r);
        } else {
            Gdiplus::GraphicsPath p;
            float d = radius * 2;
            p.AddArc(r.X, r.Y, d, d, 180, 90);
            p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
            p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
            p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
            p.CloseFigure();
            g->FillPath(&b, &p);
        }
    }

    static void drawTextOn(Gdiplus::Graphics* g, const std::wstring& text, Gdiplus::Font& font,
                           const Gdiplus::RectF& rect, const Gdiplus::Color& color,
                           Gdiplus::StringAlignment align = Gdiplus::StringAlignmentNear, bool wrap = false) {
        Gdiplus::SolidBrush brush(color);
        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(align);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        fmt.SetFormatFlags(wrap ? 0 : Gdiplus::StringFormatFlagsNoWrap);
        g->DrawString(text.c_str(), -1, &font, rect, &fmt, &brush);
    }

    void drawRegion(const Region& region) {
        int count = entityCountInRegion(project_, region.id);
        auto* g = pages_.back()->graphics.get();
        fill(g, Gdiplus::RectF(90, (float)y_, 8, 44), rgbc(62, 99, 221), 3.0f);
        drawTextOn(g, L"[" + region.layer + L"]  " + region.name, *fonts_.h1,
                   Gdiplus::RectF(110, (float)y_ - 1, 720, 30), rgbc(24, 36, 52));
        std::wstring meta = std::to_wstring(count) + L" 个实体";
        int rels = relationCountForRegion(project_, region.id);
        if (rels > 0) meta += L"  ·  " + std::to_wstring(rels) + L" 条区域关系";
        drawTextOn(g, meta, *fonts_.smallFont, Gdiplus::RectF(850, (float)y_ + 2, 300, 24), rgbc(120, 130, 145),
                   Gdiplus::StringAlignmentFar);
        y_ += 56;

        bool hasEntity = false;
        for (const auto& e : project_.entities) {
            if (e.regionId != region.id) continue;
            hasEntity = true;
            drawEntity(e);
        }
        if (!hasEntity) {
            ensure(34);
            drawTextOn(pages_.back()->graphics.get(), L"本区域暂无实体。", *fonts_.body,
                       Gdiplus::RectF(110, (float)y_, 900, 28), rgbc(130, 140, 155));
            y_ += 36;
        }

        std::vector<const Relation*> regionRels;
        for (const auto& r : project_.relations) {
            const Entity* a = findEntity(project_, r.sourceId);
            const Entity* b = findEntity(project_, r.targetId);
            if (a && b && a->regionId == region.id && b->regionId == region.id) regionRels.push_back(&r);
        }
        if (!regionRels.empty()) {
            ensure(54);
            auto* g2 = pages_.back()->graphics.get();
            drawTextOn(g2, L"区域关系", *fonts_.h2, Gdiplus::RectF(110, (float)y_, 300, 26), rgbc(24, 36, 52));
            y_ += 34;
            for (const Relation* r : regionRels) {
                ensure(26);
                auto* gr = pages_.back()->graphics.get();
                const Entity* a = findEntity(project_, r->sourceId);
                const Entity* b = findEntity(project_, r->targetId);
                drawTextOn(gr, (a ? a->name : L"?") + L"  →  " + (b ? b->name : L"?"), *fonts_.body,
                           Gdiplus::RectF(120, (float)y_, 520, 24), rgbc(60, 72, 88));
                drawTextOn(gr, cardinalityShort(r->cardinality), *fonts_.body,
                           Gdiplus::RectF(660, (float)y_, 80, 24), rgbc(62, 99, 221));
                drawTextOn(gr, r->generateFk ? L"物理外键" : L"逻辑关系", *fonts_.smallFont,
                           Gdiplus::RectF(760, (float)y_, 120, 24), rgbc(120, 130, 145));
                y_ += 24;
            }
            y_ += 16;
        }
        y_ += 12;
    }

    void drawEntity(const Entity& e) {
        ensure(90);
        auto* g = pages_.back()->graphics.get();
        fill(g, Gdiplus::RectF(102, (float)y_, 1048, 42), rgbc(246, 248, 252), 8.0f);
        drawTextOn(g, e.name, *fonts_.h2, Gdiplus::RectF(118, (float)y_ + 4, 520, 34), rgbc(24, 36, 52));
        drawTextOn(g, e.table, *fonts_.mono, Gdiplus::RectF(700, (float)y_ + 8, 430, 26), rgbc(90, 100, 115),
                   Gdiplus::StringAlignmentFar);
        y_ += 48;
        if (!e.comment.empty()) {
            drawTextOn(g, e.comment, *fonts_.smallFont, Gdiplus::RectF(118, (float)y_, 1000, 22), rgbc(120, 130, 145));
            y_ += 24;
        }

        std::vector<const Column*> cols;
        for (const auto& c : e.columns) if (c.pk) cols.push_back(&c);
        for (const auto& c : e.columns) if (!c.pk) cols.push_back(&c);
        ensure(30 + 26);
        g = pages_.back()->graphics.get();
        drawTextOn(g, L"字段", *fonts_.smallFont, Gdiplus::RectF(118, (float)y_, 190, 22), rgbc(120, 130, 145));
        drawTextOn(g, L"物理名", *fonts_.smallFont, Gdiplus::RectF(310, (float)y_, 160, 22), rgbc(120, 130, 145));
        drawTextOn(g, L"类型", *fonts_.smallFont, Gdiplus::RectF(480, (float)y_, 170, 22), rgbc(120, 130, 145));
        drawTextOn(g, L"键", *fonts_.smallFont, Gdiplus::RectF(660, (float)y_, 50, 22), rgbc(120, 130, 145));
        drawTextOn(g, L"说明", *fonts_.smallFont, Gdiplus::RectF(720, (float)y_, 420, 22), rgbc(120, 130, 145));
        y_ += 26;
        Gdiplus::Pen line(rgbc(230, 235, 243), 1.0f);
        g->DrawLine(&line, 110.0f, (float)y_, 1150.0f, (float)y_);
        y_ += 4;
        for (const Column* c : cols) {
            ensure(26);
            auto* gg = pages_.back()->graphics.get();
            if (c->pk) {
                fill(gg, Gdiplus::RectF(118, (float)y_ + 4, 38, 18), rgbc(232, 239, 255), 4.0f);
                drawTextOn(gg, L"PK", *fonts_.smallFont, Gdiplus::RectF(118, (float)y_ + 3, 38, 20), rgbc(62, 99, 221),
                           Gdiplus::StringAlignmentCenter);
            }
            drawTextOn(gg, c->name, *fonts_.body, Gdiplus::RectF(164, (float)y_, 140, 24), rgbc(36, 48, 64));
            drawTextOn(gg, c->code, *fonts_.mono, Gdiplus::RectF(310, (float)y_, 160, 24), rgbc(90, 100, 115));
            drawTextOn(gg, columnCardType(*c), *fonts_.mono, Gdiplus::RectF(480, (float)y_, 170, 24), rgbc(90, 60, 180));
            drawTextOn(gg, c->comment, *fonts_.smallFont, Gdiplus::RectF(720, (float)y_, 420, 24), rgbc(110, 120, 135));
            y_ += 26;
        }
        y_ += 18;
    }

    static bool encodeJpeg(Gdiplus::Bitmap& bmp, std::string& out) {
        UINT num = 0, size = 0;
        Gdiplus::GetImageEncodersSize(&num, &size);
        if (size == 0) return false;
        std::vector<BYTE> buffer(size);
        auto* encoders = (Gdiplus::ImageCodecInfo*)buffer.data();
        Gdiplus::GetImageEncoders(num, size, encoders);
        CLSID clsid{};
        bool found = false;
        for (UINT i = 0; i < num; ++i) {
            if (wcscmp(encoders[i].MimeType, L"image/jpeg") == 0) {
                clsid = encoders[i].Clsid;
                found = true;
                break;
            }
        }
        if (!found) return false;
        IStream* stream = nullptr;
        if (CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK) return false;
        Gdiplus::EncoderParameters params;
        params.Count = 1;
        params.Parameter[0].Guid = Gdiplus::EncoderQuality;
        params.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
        params.Parameter[0].NumberOfValues = 1;
        ULONG quality = 90;
        params.Parameter[0].Value = &quality;
        Gdiplus::Status st = bmp.Save(stream, &clsid, &params);
        if (st != Gdiplus::Ok) { stream->Release(); return false; }
        STATSTG stat{};
        if (stream->Stat(&stat, STATFLAG_NONAME) != S_OK) { stream->Release(); return false; }
        HGLOBAL h = nullptr;
        if (GetHGlobalFromStream(stream, &h) != S_OK || !h) { stream->Release(); return false; }
        void* data = GlobalLock(h);
        if (!data) { stream->Release(); return false; }
        out.assign((const char*)data, (size_t)stat.cbSize.QuadPart);
        GlobalUnlock(h);
        stream->Release();
        return true;
    }

    static std::string buildPdf(const std::vector<std::string>& images) {
        std::string pdf = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
        int n = (int)images.size();
        int maxId = 3 * n + 2;
        std::vector<size_t> offsets((size_t)maxId + 1, 0);
        auto obj = [&](int id, const std::string& body) {
            offsets[(size_t)id] = pdf.size();
            pdf += std::to_string(id) + " 0 obj\n" + body + "\nendobj\n";
        };
        obj(1, "<< /Type /Catalog /Pages 2 0 R >>");
        std::string kids;
        for (int i = 0; i < n; ++i) {
            if (i) kids += " ";
            kids += std::to_string(5 + 3 * i) + " 0 R";
        }
        obj(2, "<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(n) + " >>");
        for (int i = 0; i < n; ++i) {
            int imageId = 3 + 3 * i;
            int contentId = 4 + 3 * i;
            int pageId = 5 + 3 * i;
            std::string img = "<< /Type /XObject /Subtype /Image /Width " + std::to_string(kPageW) +
                " /Height " + std::to_string(kPageH) + " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /DCTDecode /Length " +
                std::to_string(images[(size_t)i].size()) + " >>\nstream\n";
            img += images[(size_t)i];
            img += "\nendstream";
            obj(imageId, img);
            std::string content = "q 595 0 0 842 0 0 cm /Im0 Do Q\n";
            obj(contentId, "<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content + "endstream");
            obj(pageId, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /XObject << /Im0 " +
                std::to_string(imageId) + " 0 R >> /ProcSet [/PDF /ImageC] >> /Contents " + std::to_string(contentId) + " 0 R >>");
        }
        size_t xref = pdf.size();
        pdf += "xref\n0 " + std::to_string(maxId + 1) + "\n";
        pdf += "0000000000 65535 f \n";
        for (int i = 1; i <= maxId; ++i) {
            std::ostringstream oss;
            oss << std::setw(10) << std::setfill('0') << offsets[(size_t)i] << " 00000 n \n";
            pdf += oss.str();
        }
        pdf += "trailer\n<< /Size " + std::to_string(maxId + 1) + " /Root 1 0 R >>\nstartxref\n" +
               std::to_string(xref) + "\n%%EOF\n";
        return pdf;
    }

    const Project& project_;
    Fonts fonts_;
    std::vector<std::unique_ptr<Page>> pages_;
    int y_ = 0;
};

} // namespace

bool exportModelReportPdf(const std::wstring& path, const Project& project, std::wstring* error) {
    ReportBuilder builder(project);
    std::string pdf;
    if (!builder.build(pdf, error)) return false;
    if (!writeFileBytesAtomic(path, pdf, error)) return false;
    return true;
}

} // namespace dm
