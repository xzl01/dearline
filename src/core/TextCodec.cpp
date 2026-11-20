#include "core/TextCodec.h"

#include <QStringDecoder>

#include <cerrno>
#include <climits>

#ifdef DEARLINE_HAVE_ICONV
#include <iconv.h>
#endif

namespace Dearline {

namespace {

QString fromUtf8OrLatin1(const QByteArray &data)
{
    const QString text = QString::fromUtf8(data);
    if (text.contains(QChar::ReplacementCharacter))
        return QString::fromLatin1(data);
    return text;
}

#ifdef DEARLINE_HAVE_ICONV
bool decodeWithIconv(const QByteArray &data, const QByteArray &charset, QString *out)
{
    iconv_t cd = iconv_open("UTF-8", charset.constData());
    if (cd == reinterpret_cast<iconv_t>(-1))
        return false;

    QByteArray result;
    result.resize(int(data.size()) * 2 + 16);
    char *inPtr = const_cast<char *>(data.constData());
    size_t inLeft = size_t(data.size());
    char *outPtr = result.data();
    size_t outLeft = size_t(result.size());
    bool ok = true;
    while (inLeft > 0) {
        const size_t rc = iconv(cd, &inPtr, &inLeft, &outPtr, &outLeft);
        if (rc != size_t(-1))
            continue;
        if (errno == E2BIG) {
            const int used = int(result.size() - outLeft);
            result.resize(result.size() * 2 + 16);
            outPtr = result.data() + used;
            outLeft = size_t(result.size() - used);
            continue;
        }
        ok = false; // EILSEQ / EINVAL：不是该字符集的合法字节，交给上层兜底
        break;
    }
    iconv_close(cd);
    if (!ok)
        return false;
    result.resize(int(result.size() - outLeft));
    *out = QString::fromUtf8(result);
    return true;
}
#endif

} // namespace

QString decodeText(const QByteArray &data, const QString &charset)
{
    const QString cs = charset.trimmed().toLower();
    if (cs.isEmpty() || cs == QStringLiteral("utf-8") || cs == QStringLiteral("utf8")
        || cs == QStringLiteral("us-ascii") || cs == QStringLiteral("ascii")) {
        return fromUtf8OrLatin1(data);
    }
    if (cs.startsWith(QStringLiteral("iso-8859")) || cs.startsWith(QStringLiteral("latin")))
        return QString::fromLatin1(data);

    const QByteArray name = charset.trimmed().toUtf8();
    QStringDecoder decoder(name.constData());
    if (decoder.isValid()) {
        const QString text = decoder.decode(QByteArrayView(data));
        if (!decoder.hasError())
            return text;
    }

#ifdef DEARLINE_HAVE_ICONV
    if (QString text; decodeWithIconv(data, name, &text))
        return text;
#endif

    return fromUtf8OrLatin1(data);
}

} // namespace Dearline
