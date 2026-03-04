/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Framing.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:52 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/04 19:44:56 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef FRAMING_HPP
# define FRAMING_HPP

# include <string>// We operate on std::string buffers.
# include <vector>// We return a list of extracted lines.

class Framing // Util class: no instances needed.
{
public:
    static std::vector<std::string> extractLines(std::string &inbuf);
    // Takes the input buffer (contains raw bytes).
    // Pulls out all complete lines that end with "\r\n".
    // Returns those lines WITHOUT "\r\n".
    // Leaves partial leftovers inside inbuf.

    static void enforceLimits(std::string &inbuf);
    // Prevents bugs in clients from growing inbuf forever.

private:
    Framing(); // Private constructor: blocks instantiation.
};

#endif