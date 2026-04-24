/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot_utils.cpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 10:50:24 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/24 17:23:16 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Bot_utils.hpp"

#include <sstream>
#include <cstddef>

std::string ltrim(const std::string &s)
{
    const std::string ws = " \t\r\n";
    std::string::size_type b = s.find_first_not_of(ws);
    if (b == std::string::npos)
        return "";
    return s.substr(b);
}

std::string senderNickFromRaw(const std::string &raw)
{
    if (raw.empty() || raw[0] != ':')
        return "";

    std::string::size_type sp = raw.find(' ');
    if (sp == std::string::npos || sp <= 1)
        return "";

    std::string prefix = raw.substr(1, sp - 1); // nick!user@host OR servername
    std::string::size_type bang = prefix.find('!');
    if (bang != std::string::npos)
        return prefix.substr(0, bang);

    return prefix;
}

std::vector<std::string> splitWords(const std::string &s)
{
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string w;
    while (iss >> w)
        out.push_back(w);
    return out;
}

std::string ircColor(int fg, const std::string &s, int bg)
{
    std::ostringstream oss;
    oss << "\x03";
    if (fg < 10) oss << "0";
    oss << fg;

    if (bg >= 0)
    {
        oss << ",";
        if (bg < 10) oss << "0";
        oss << bg;
    }

    return oss.str() + s + "\x0F";
}

void themeFlavor(const std::string &theme, std::string &head, std::string &tail)
{
    if (theme == "neon") {
        head = "⚡";
        tail = "⚡ Move with energy.";
    } else if (theme == "cozy") {
        head = "🕯️";
        tail = "🕯️ Soft steps still count.";
    } else if (theme == "42") {
        head = "✦";
        tail = "✦ The answer is: keep going.";
    } else if (theme == "girly") {
        head = "💗";
        tail = "💗 You've got this.";
    } else {
        head = "🔮";
        tail = "";
    }
}
