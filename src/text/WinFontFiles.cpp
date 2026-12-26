#include "text/WinFontFiles.h"

#include <QDir>
#include <QSet>
#include <QVarLengthArray>

#include <qt_windows.h>
#include <dwrite_3.h>

namespace qb {
namespace winfonts {

namespace {

// an object of DirectWrite, released at the end
template <typename T>
struct Ref {
    T *p = nullptr;
    Ref() = default;
    Ref(const Ref &) = delete;
    Ref &operator=(const Ref &) = delete;
    ~Ref()
    {
        if (p)
            p->Release();
    }
    T **put()
    {
        if (p)
            p->Release();
        p = nullptr;
        return &p;
    }
    T *operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

// whether one of the names, in any language, is `family`
bool named(IDWriteLocalizedStrings *names, const QString &family)
{
    for (UINT32 i = 0; i < names->GetCount(); ++i) {
        UINT32 length = 0;
        if (FAILED(names->GetStringLength(i, &length)) || length != UINT32(family.size()))
            continue;
        QVarLengthArray<wchar_t, 64> text(qsizetype(length) + 1);
        if (SUCCEEDED(names->GetString(i, text.data(), length + 1))
            && family.compare(QStringView(text.data(), qsizetype(length)), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

// whether the family itself or one of its designs has the name
bool belongs(IDWriteFontFamily *whole, const QString &family)
{
    Ref<IDWriteLocalizedStrings> names;
    if (SUCCEEDED(whole->GetFamilyNames(names.put())) && named(names.p, family))
        return true;
    for (UINT32 i = 0; i < whole->GetFontCount(); ++i) {
        Ref<IDWriteFont> font;
        BOOL there = FALSE;
        if (SUCCEEDED(whole->GetFont(i, font.put()))
            && SUCCEEDED(font->GetInformationalStrings(DWRITE_INFORMATIONAL_STRING_WIN32_FAMILY_NAMES, names.put(), &there)) && there
            && named(names.p, family))
            return true;
    }
    return false;
}

// the files of one face; none when they are not files of this computer
QStringList filesOfFace(IDWriteFontFace *face)
{
    QStringList out;
    UINT32 count = 0;
    if (FAILED(face->GetFiles(&count, nullptr)) || count == 0)
        return out;
    QVarLengthArray<IDWriteFontFile *, 2> files(count, nullptr);
    if (FAILED(face->GetFiles(&count, files.data())))
        return out;
    for (IDWriteFontFile *file : files) {
        const void *key = nullptr;
        UINT32 keySize = 0, length = 0;
        Ref<IDWriteFontFileLoader> loader;
        Ref<IDWriteLocalFontFileLoader> local;
        if (SUCCEEDED(file->GetReferenceKey(&key, &keySize)) && SUCCEEDED(file->GetLoader(loader.put()))
            && SUCCEEDED(loader->QueryInterface(__uuidof(IDWriteLocalFontFileLoader), reinterpret_cast<void **>(local.put())))
            && SUCCEEDED(local->GetFilePathLengthFromKey(key, keySize, &length)) && length > 0) {
            QVarLengthArray<wchar_t, MAX_PATH> path(qsizetype(length) + 1);
            if (SUCCEEDED(local->GetFilePathFromKey(key, keySize, path.data(), length + 1)))
                out << QDir::fromNativeSeparators(QString::fromWCharArray(path.data(), qsizetype(length)));
        }
        file->Release();
    }
    return out;
}

} // namespace

QStringList filesOf(const QString &wanted)
{
    QStringList out;
    const QString family = wanted.trimmed();
    Ref<IDWriteFactory6> factory;
    Ref<IDWriteFontCollection2> fonts;
    if (family.isEmpty()
        || FAILED(::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown **>(factory.put())))
        || FAILED(factory->GetSystemFontCollection(FALSE, DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, fonts.put())))
        return out;
    // the family by its name, else the one that has a design of this name
    Ref<IDWriteFontFamily2> whole;
    UINT32 at = 0;
    BOOL exists = FALSE;
    if (FAILED(fonts->FindFamilyName(reinterpret_cast<const wchar_t *>(family.utf16()), &at, &exists)) || !exists
        || FAILED(fonts->GetFontFamily(at, whole.put()))) {
        const UINT32 count = fonts->GetFontFamilyCount();
        for (at = 0; at < count; ++at)
            if (SUCCEEDED(fonts->GetFontFamily(at, whole.put())) && belongs(whole.p, family))
                break;
        if (at == count)
            return out;
    }
    QSet<QString> seen;
    for (UINT32 i = 0; i < whole->GetFontCount(); ++i) {
        Ref<IDWriteFont> font;
        Ref<IDWriteFontFace> face;
        // (a bold or slanted face that Windows only draws from another one has that one's file)
        if (FAILED(static_cast<IDWriteFontList *>(whole.p)->GetFont(i, font.put())) || FAILED(font->CreateFontFace(face.put())))
            continue;
        for (const QString &path : filesOfFace(face.p)) {
            if (seen.contains(path.toLower()))
                continue;
            seen.insert(path.toLower());
            out << path;
        }
    }
    return out;
}

} // namespace winfonts
} // namespace qb
