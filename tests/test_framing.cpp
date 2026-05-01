#include <iostream>
#include <vector>
#include <string>
#include <cstdlib>

#include "Framing.hpp"

static void expect(bool ok, const std::string& msg)
{
    if (!ok) {
        std::cerr << "FAIL: " << msg << std::endl;
        std::exit(1);
    }
    std::cout << "OK: " << msg << std::endl;
}

int main()
{
    std::string in;

    // 1) No delimiter yet -> no lines
    in += "NICK azy";
    std::vector<std::string> lines = Framing::extractLines(in);
    expect(lines.size() == 0, "no \\r\\n -> no extracted lines");
    expect(in == "NICK azy", "buffer keeps partial data");

    // 2) Complete the line across a second "packet"
    in += "abeth\r\n";
    lines = Framing::extractLines(in);
    expect(lines.size() == 1, "split line completes -> 1 line extracted");
    expect(lines[0] == "NICK azyabeth", "extracted line matches joined content");
    expect(in.empty(), "buffer emptied after extracting complete line");

    // 3) Two lines in one packet
    in += "USER u 0 * :Real Name\r\nPING 123\r\n";
    lines = Framing::extractLines(in);
    expect(lines.size() == 2, "two lines in one buffer -> 2 extracted");
    expect(lines[0] == "USER u 0 * :Real Name", "first line correct");
    expect(lines[1] == "PING 123", "second line correct");
    expect(in.empty(), "buffer empty after extracting all complete lines");

    // 4) Line + partial next line (classic TCP behavior)
    in += "JOIN #42\r\nPRIV";
    lines = Framing::extractLines(in);
    expect(lines.size() == 1, "one full line + one partial -> only 1 extracted");
    expect(lines[0] == "JOIN #42", "JOIN extracted correctly");
    expect(in == "PRIV", "partial next command remains in buffer");

    std::cout << "\nAll framing tests passed.\n";
    return 0;
}