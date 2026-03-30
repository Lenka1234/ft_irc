/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Framing.cpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:24 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/30 22:51:00 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Framing.hpp" 

static const std::size_t MAX_INBUF = 64 * 1024;

Framing::Framing() {} // Private constructor definition (never used).

void Framing::enforceLimits(std::string &inbuf)
{
    if (inbuf.size() > MAX_INBUF) // If buffer is too large...
        inbuf.erase(0, inbuf.size() - (MAX_INBUF / 2)); // ...keep only the last half.
    // Alternative later: disconnect the client instead (stricter).
}

std::vector<std::string> Framing::extractLines(std::string &inbuf)
{
    std::vector<std::string> lines;// Collected complete lines.
    std::size_t pos; // Position of delimiter.

    enforceLimits(inbuf);

    while ((pos = inbuf.find('\n')) != std::string::npos) // While a full line exists...
    {
        std::string line = inbuf.substr(0, pos); //everything before '\n'
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);
        
        if (!line.empty())
            lines.push_back(line);
        
        inbuf.erase(0, pos + 1); // Remove line +  "n".
    }
    return lines;// Return all complete lines found.
}