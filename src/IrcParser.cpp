/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   IrcParser.cpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 16:28:32 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/16 08:48:20 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/IrcParser.hpp" 

IrcParser::IrcParser() {} // Private constructor

std::string IrcParser::toUpper(const std::string &s)
{
    std::string out = s; // Copy input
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

    // 1) Optional prefix: ":nick!user@host COMMAND ..." (clients can send it; usually servers do)
    if (i < line.size() && line[i] == ':')
    {
        std::size_t sp = line.find(' ');
        if (sp == std::string::npos)
            return out;                        // …it’s malformed; return empty command.
        i = sp + 1;                            // move cursor to the start of COMMAND.
    }

    // 2) Skip spaces before command (defensive; some clients send extra spaces)
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
        ++i;

    // 3) Read command token
    std::size_t start = i;
    while (i < line.size() && line[i] != ' ')
        ++i;
    out.cmd = toUpper(line.substr(start, i - start)); // Extract command and uppercase it.

    // 4) Read parameters
    while (i < line.size())
    {
        while (i < line.size() && line[i] == ' ') 
            ++i;
        if (i >= line.size())
            break;

        if (line[i] == ':')
        {
            out.params.push_back(line.substr(i + 1)); // Everything after ':' is ONE param.
            break;
        }

        start = i;// normal param begins here.
        while (i < line.size() && line[i] != ' ') // param ends at next space.
            ++i;
        out.params.push_back(line.substr(start, i - start)); // store param.
    }

    return out;
}