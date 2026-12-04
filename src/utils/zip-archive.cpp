#include "utils/zip-archive.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStringList>

#include "utils/third_party/miniz/miniz.h"

namespace kai::utils {

namespace {

// O miniz lê e grava através do QFile: caminhos com acento funcionam também no Windows.
size_t readFromFile(void *opaque, mz_uint64 offset, void *buffer, size_t count)
{
    auto *file = static_cast<QFile *>(opaque);
    if (!file->seek(static_cast<qint64>(offset))) return 0;
    const qint64 got = file->read(static_cast<char *>(buffer), static_cast<qint64>(count));
    return got < 0 ? 0 : static_cast<size_t>(got);
}

size_t writeToFile(void *opaque, mz_uint64 offset, const void *buffer, size_t count)
{
    auto *file = static_cast<QFile *>(opaque);
    if (!file->seek(static_cast<qint64>(offset))) return 0;
    const qint64 put = file->write(static_cast<const char *>(buffer), static_cast<qint64>(count));
    return put < 0 ? 0 : static_cast<size_t>(put);
}

ZipResult failure(const char *code, const QString &detail = QString())
{
    ZipResult r;
    r.error = QLatin1String(code);
    r.detail = detail;
    return r;
}

bool safeEntryName(const QString &name)
{
    if (name.isEmpty() || name.startsWith(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))
        || name.contains(QLatin1Char(':'))) {
        return false;
    }
    const QStringList parts = name.split(QLatin1Char('/'));
    for (int i = 0; i < parts.size(); ++i) {
        const QString &part = parts.at(i);
        const bool trailingSlash = part.isEmpty() && i == parts.size() - 1;
        if (!trailingSlash && (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))) {
            return false;
        }
    }
    return true;
}

struct Entry {
    mz_uint index = 0;
    QString name;
};

} // namespace

ZipResult zipDirectory(const QString &directory, const QString &zipPath)
{
    const QDir dir(directory);
    if (!dir.exists()) return failure("read", directory);
    const QString partial = zipPath + QStringLiteral(".part");
    QFile out(partial);
    if (!out.open(QIODevice::ReadWrite | QIODevice::Truncate)) return failure("write", zipPath);
    mz_zip_archive zip{};
    zip.m_pWrite = writeToFile;
    zip.m_pIO_opaque = &out;
    if (!mz_zip_writer_init(&zip, 0)) return failure("write", zipPath);
    const auto abort = [&](const char *code, const QString &detail) {
        mz_zip_writer_end(&zip);
        out.close();
        QFile::remove(partial);
        return failure(code, detail);
    };

    QStringList files;
    QDirIterator it(dir.absolutePath(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) files << dir.relativeFilePath(it.next());
    files.sort();
    for (const QString &relative : std::as_const(files)) {
        QFile file(dir.absoluteFilePath(relative));
        if (!file.open(QIODevice::ReadOnly)) return abort("read", relative);
        const QByteArray data = file.readAll();
        const QByteArray name = (dir.dirName() + QLatin1Char('/') + relative).toUtf8();
        if (!mz_zip_writer_add_mem(&zip, name.constData(), data.constData(), static_cast<size_t>(data.size()),
                                   MZ_DEFAULT_COMPRESSION)) {
            return abort("write", relative);
        }
    }
    if (!mz_zip_writer_finalize_archive(&zip)) return abort("write", zipPath);
    mz_zip_writer_end(&zip);
    out.close();
    QFile::remove(zipPath);
    if (!QFile::rename(partial, zipPath)) {
        QFile::remove(partial);
        return failure("write", zipPath);
    }
    ZipResult r;
    r.ok = true;
    return r;
}

ZipResult unzipProject(const QString &zipPath, const QString &targetDir, qint64 maxBytes, int maxEntries)
{
    QFile in(zipPath);
    if (!in.open(QIODevice::ReadOnly)) return failure("read", zipPath);
    mz_zip_archive zip{};
    zip.m_pRead = readFromFile;
    zip.m_pIO_opaque = &in;
    if (!mz_zip_reader_init(&zip, static_cast<mz_uint64>(in.size()), 0)) return failure("read", zipPath);
    struct Closer {
        mz_zip_archive *zip;
        ~Closer() { mz_zip_reader_end(zip); }
    } closer{&zip};

    // 1) Confere TUDO antes de gravar qualquer coisa.
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    if (count > static_cast<mz_uint>(maxEntries)) return failure("too_many");
    QVector<Entry> entries;
    QString top;
    qint64 total = 0;
    bool hasManifest = false;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) return failure("read", zipPath);
        const QString name = QString::fromUtf8(stat.m_filename);
        if (!safeEntryName(name)) return failure("unsafe_entry", name);
        // Modo Unix nos 16 bits altos: link simbólico não entra.
        if (((stat.m_external_attr >> 16) & 0170000) == 0120000) return failure("unsafe_entry", name);
        total += static_cast<qint64>(stat.m_uncomp_size);
        if (stat.m_uncomp_size > static_cast<mz_uint64>(maxBytes) || total > maxBytes) return failure("too_large", name);
        const QString first = name.section(QLatin1Char('/'), 0, 0);
        if (top.isEmpty()) top = first;
        if (first != top || !name.contains(QLatin1Char('/'))) return failure("not_a_project", name);
        if (name == top + QStringLiteral("/kai.yml")) hasManifest = true;
        if (!mz_zip_reader_is_file_a_directory(&zip, i)) entries << Entry{i, name};
    }
    if (!hasManifest || !top.endsWith(QLatin1String(".kai"), Qt::CaseInsensitive)) return failure("not_a_project", top);
    const QString project = QDir(targetDir).absoluteFilePath(top);
    if (QFileInfo::exists(project)) return failure("exists", project);

    // 2) Extrai; um erro no meio remove o que foi criado.
    qint64 written = 0;
    for (const Entry &entry : std::as_const(entries)) {
        const QString path = QDir(targetDir).absoluteFilePath(entry.name);
        const auto broken = [&project](const char *code, const QString &detail) {
            QDir(project).removeRecursively();
            return failure(code, detail);
        };
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) return broken("write", entry.name);
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return broken("write", entry.name);
        struct Sink {
            QFile *file;
            qint64 *written;
            qint64 limit;
        } sink{&out, &written, maxBytes};
        const auto callback = [](void *opaque, mz_uint64, const void *buffer, size_t n) -> size_t {
            auto *s = static_cast<Sink *>(opaque);
            // O tamanho declarado pode mentir: o limite vale para o que sai de fato.
            *s->written += static_cast<qint64>(n);
            if (*s->written > s->limit) return 0;
            return s->file->write(static_cast<const char *>(buffer), static_cast<qint64>(n)) == static_cast<qint64>(n)
                ? n : 0;
        };
        if (!mz_zip_reader_extract_to_callback(&zip, entry.index, callback, &sink, 0)) {
            return broken(written > maxBytes ? "too_large" : "read", entry.name);
        }
    }
    ZipResult r;
    r.ok = true;
    r.projectDir = project;
    return r;
}

} // namespace kai::utils
