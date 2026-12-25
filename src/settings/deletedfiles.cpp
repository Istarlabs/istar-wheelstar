// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings/deletedfiles.h"

#include <istar/core/writefile.h>

#include <KLocalizedString>

#include <QFile>

namespace Wheelstar::Settings
{
    std::expected<void, QString> DeletedFiles::remove(const QString& path)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
        {
            return std::unexpected(file.errorString());
        }

        const QByteArray content = file.readAll();

        if (file.error() != QFileDevice::NoError || !file.remove())
        {
            return std::unexpected(file.errorString());
        }

        m_contents.insert(path, content);
        return {};
    }

    std::expected<void, QString> DeletedFiles::restore(const QString& path)
    {
        const auto content = m_contents.constFind(path);

        if (content == m_contents.cend() || QFile::exists(path))
        {
            return std::unexpected(i18n("A profile with that name already exists."));
        }

        if (const QString reason = Istar::writeFile(path, *content); !reason.isEmpty())
        {
            return std::unexpected(reason);
        }

        m_contents.erase(content);
        return {};
    }
} // namespace Wheelstar::Settings
