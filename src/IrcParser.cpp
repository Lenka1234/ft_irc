/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   IrcParser.cpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 16:28:32 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:04:33 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/IrcParser.hpp"

IrcParser::IrcParser() {}

std::string IrcParser::toUpper(const std::string &s)
{
    std::string out = s;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        if (out[i] >= 'a' && out[i] <= 'z')
            out[i] = out[i] - ('a' - 'A');
    }
    return out;
}

IrcCommand IrcParser::parse(const std::string &line)
{
    IrcCommand out;
    std::size_t i = 0;

    if (i < line.size() && line[i] == ':')
    {
        std::size_t sp = line.find(' ');
        if (sp == std::string::npos)
            return out;
        i = sp + 1;
    }

    while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
        ++i;

    std::size_t start = i;
    while (i < line.size() && line[i] != ' ')
        ++i;
    out.cmd = toUpper(line.substr(start, i - start));

    while (i < line.size())
    {
        while (i < line.size() && line[i] == ' ')
            ++i;
        if (i >= line.size())
            break;

        if (line[i] == ':')
        {
            out.params.push_back(line.substr(i + 1));
            break;
        }

        start = i;
        while (i < line.size() && line[i] != ' ')
            ++i;
        out.params.push_back(line.substr(start, i - start));
    }

    return out;
}
