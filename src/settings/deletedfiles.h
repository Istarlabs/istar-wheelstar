// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

#include <expected>

namespace Wheelstar::Settings
{
    /// Deletes files and brings them back on request, for as long as the program runs. Meant for small ones such as a
    /// profile: the content is kept in memory.
    class DeletedFiles
    {
    public:
        /// A file that cannot be read stays where it is: it could not be brought back.
        std::expected<void, QString> remove(const QString& path);
        /// Never overwrites a file that has taken the place since. A file that cannot be written can be tried again.
        std::expected<void, QString> restore(const QString& path);

    private:
        QHash<QString, QByteArray> m_contents;
    };
} // namespace Wheelstar::Settings
