/* Standalone test: g++ -std=c++17 -I.. test_parser.cpp && ./a.out */
#include "ChiakiLogParser.h"

static int failures = 0;
#define CHECK(x) do { if(!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); failures++; } } while(0)

static void Feed(ChiakiLogParser& parser, const std::string& text, std::size_t step)
{
    for(std::size_t pos = 0; pos < text.size(); pos += step)
    {
        std::string part = text.substr(pos, step);
        parser.Feed(part.data(), part.size());
    }
}

int main()
{
    const std::string log =
        "[2027-01-01 14:16:24:634634] [I] Enabling DualSense features\n"
        "[2027-01-01 14:16:24:700700] [V] Pad info packet: \n"
        "[2027-01-01 14:16:24:700700] [V] Set LED state to - red: 0, green: 0, blue: 40\n"
        "[2027-01-01 14:16:25:700700] [V] Set LED state to - red: ff, green: a0, blue: 7\r\n";

    for(std::size_t step = 1; step < 90; step++)
    {
        ChiakiLogParser parser;
        Feed(parser, log, step);
        CHECK(parser.has_color && parser.verbose && parser.streaming && !parser.ended);
        CHECK(parser.red == 0xFF && parser.green == 0xA0 && parser.blue == 0x07);
    }

    ChiakiLogParser parser;
    Feed(parser, "[x] [I] Set LED state to - red: 1, green: 2, blue: 3\n", 10);
    Feed(parser, "[x] [V] Set LED state to - red: 1, green: 2\n[\n[x] [\n[x] [V]\n\n", 10);
    Feed(parser, "[x] [V] Set LED state to - red: 1ff, green: 2, blue: 3\n", 10);
    CHECK(!parser.has_color);
    Feed(parser, "[x] [V] Set LED state to - red: 1, green: 2, blue: 3", 10);
    CHECK(!parser.has_color);
    Feed(parser, "\n[x] [I] Session has quit\n", 10);
    CHECK(parser.has_color && parser.ended);

    std::printf(failures ? "%d failure(s)\n" : "All tests passed\n", failures);
    return(failures != 0);
}
