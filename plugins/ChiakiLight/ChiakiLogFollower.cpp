/*---------------------------------------------------------*\
| ChiakiLogFollower.cpp                                     |
|                                                           |
|   Finds the newest chiaki session log and follows it      |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "ChiakiLogFollower.h"

#include <QDir>
#include <QStandardPaths>

#define SCAN_INTERVAL_MS        1000
#define READ_CHUNK_SIZE         (256 * 1024)
#define READ_CHUNKS_PER_POLL    16

/*---------------------------------------------------------*\
| The verbose log gets a line every few seconds at worst,   |
| so a longer silence means chiaki crashed or was killed    |
\*---------------------------------------------------------*/
#define SILENCE_TIMEOUT_MS      30000

QString ChiakiLogFollower::DefaultDirectory()
{
    /*-----------------------------------------------------*\
    | Same place as chiaki's AppDataLocation, but for its   |
    | own organization and application names                 |
    \*-----------------------------------------------------*/
#ifdef _WIN32
    return(QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA")) + "/Chiaki/Chiaki/log");
#else
    return(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Chiaki/Chiaki/log");
#endif
}

void ChiakiLogFollower::SetDirectory(const QString& new_directory)
{
    directory = new_directory;
    file.close();
    file.setFileName(QString());
    parser.Reset();
    caught_up = false;
    live      = false;
    last_scan.invalidate();
}

bool ChiakiLogFollower::IsLive() const
{
    return(live && !parser.ended && last_growth.isValid() && !last_growth.hasExpired(SILENCE_TIMEOUT_MS));
}

void ChiakiLogFollower::OpenNewest()
{
    /*-----------------------------------------------------*\
    | The date is in the name, so the last name is the      |
    | newest. File times are not reliable here: Windows     |
    | updates them late while a file is open.               |
    \*-----------------------------------------------------*/
    QStringList names = QDir(directory).entryList({ "chiaki_session_*.log" }, QDir::Files, QDir::Name);

    if(names.isEmpty())
    {
        return;
    }

    QString path = QDir(directory).filePath(names.last());

    if(file.isOpen() && path == file.fileName())
    {
        return;
    }

    file.close();
    file.setFileName(path);
    parser.Reset();
    caught_up = false;
    live      = false;
    file.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

void ChiakiLogFollower::Poll()
{
    if(!last_scan.isValid() || last_scan.hasExpired(SCAN_INTERVAL_MS))
    {
        last_scan.start();
        OpenNewest();
    }

    if(!file.isOpen())
    {
        return;
    }

    for(unsigned int chunk_idx = 0; chunk_idx < READ_CHUNKS_PER_POLL; chunk_idx++)
    {
        QByteArray data = file.read(READ_CHUNK_SIZE);

        if(data.isEmpty())
        {
            caught_up = true;
            return;
        }

        parser.Feed(data.constData(), (std::size_t)data.size());

        if(caught_up)
        {
            live = true;
            last_growth.start();
        }
    }
}
