/*---------------------------------------------------------*\
| ChiakiLogFollower.h                                       |
|                                                           |
|   Finds the newest chiaki session log and follows it      |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <QElapsedTimer>
#include <QFile>
#include <QString>

#include "ChiakiLogParser.h"

class ChiakiLogFollower
{
public:
    static QString  DefaultDirectory();

    void            SetDirectory(const QString& new_directory);
    void            Poll();

    /*-----------------------------------------------------*\
    | A session is live once its log grows while we watch,  |
    | so a log left by an old session is never replayed     |
    \*-----------------------------------------------------*/
    bool            IsLive() const;
    const ChiakiLogParser& Parser() const   { return(parser); }
    QString         FileName() const        { return(file.fileName()); }

private:
    QString         directory;
    QFile           file;
    ChiakiLogParser parser;
    bool            caught_up   = false;
    bool            live        = false;
    QElapsedTimer   last_scan;
    QElapsedTimer   last_growth;

    void            OpenNewest();
};
