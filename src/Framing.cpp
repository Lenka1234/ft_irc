/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Framing.cpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:24 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 11:58:35 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Framing.hpp"

static const std::size_t MAX_INBUF = 64 * 1024;

Framing::Framing() {}

void Framing::enforceLimits(std::string &inbuf)
{
    if (inbuf.size() > MAX_INBUF)
        inbuf.erase(0, inbuf.size() - (MAX_INBUF / 2));
}

std::vector<std::string> Framing::extractLines(std::string &inbuf)
{
    std::vector<std::string> lines;
    std::size_t pos;

    enforceLimits(inbuf);

    while ((pos = inbuf.find('\n')) != std::string::npos)
    {
        std::string line = inbuf.substr(0, pos);
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);

        if (!line.empty())
            lines.push_back(line);

        inbuf.erase(0, pos + 1);
    }
    return lines;
}
