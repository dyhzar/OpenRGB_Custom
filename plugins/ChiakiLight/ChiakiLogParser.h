/*---------------------------------------------------------*\
| ChiakiLogParser.h                                         |
|                                                           |
|   Extracts the controller light bar color from a          |
|   chiaki-ng / chiaki-ngx session log.  No dependencies.   |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#define CHIAKI_LOG_MAX_LINE     65536

class ChiakiLogParser
{
public:
    bool            has_color   = false;
    unsigned char   red         = 0;
    unsigned char   green       = 0;
    unsigned char   blue        = 0;
    bool            verbose     = false;    /* a verbose line was seen  */
    bool            streaming   = false;    /* the PS5 stream started   */
    bool            ended       = false;    /* the session has quit     */

    void Reset()
    {
        *this = ChiakiLogParser();
    }

    /*-----------------------------------------------------*\
    | Data can be cut anywhere, the incomplete last line    |
    | is kept until the rest of it arrives                  |
    \*-----------------------------------------------------*/
    void Feed(const char* data, std::size_t size)
    {
        pending.append(data, size);

        std::size_t start = 0;
        std::size_t end;

        while((end = pending.find('\n', start)) != std::string::npos)
        {
            pending[end] = '\0';
            ParseLine(pending.c_str() + start);
            start = end + 1;
        }

        pending.erase(0, start);

        if(pending.size() > CHIAKI_LOG_MAX_LINE)
        {
            pending.clear();
        }
    }

private:
    std::string     pending;

    /*-----------------------------------------------------*\
    | [2027-01-01 14:16:24:634634] [V] Message              |
    \*-----------------------------------------------------*/
    void ParseLine(const char* line)
    {
        const char* level = (line[0] == '[') ? std::strstr(line, "] [") : nullptr;

        if(level == nullptr || level[3] == '\0' || level[4] != ']' || level[5] != ' ')
        {
            return;
        }

        const char* message = level + 6;

        if(level[3] == 'V')
        {
            unsigned int r, g, b;

            verbose = true;

            if(std::sscanf(message, "Set LED state to - red: %x, green: %x, blue: %x", &r, &g, &b) == 3
            && r <= 0xFF && g <= 0xFF && b <= 0xFF)
            {
                red         = (unsigned char)r;
                green       = (unsigned char)g;
                blue        = (unsigned char)b;
                has_color   = true;
            }
        }
        else if(std::strncmp(message, "Enabling DualSense features", 27) == 0)
        {
            streaming = true;
        }
        else if(std::strncmp(message, "Session has quit", 16) == 0)
        {
            ended = true;
        }
    }
};
