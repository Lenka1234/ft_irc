/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot_utils.hpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 10:49:46 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/19 11:30:12 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#ifndef BOT_UTILS_HPP
#define BOT_UTILS_HPP

#include <string>
#include <vector>


// whitespace
std::string ltrim(const std::string &s);

// parsing
std::string senderNickFromRaw(const std::string &raw); // ":nick!u@h CMD" -> "nick"
std::vector<std::string> splitWords(const std::string &s);

// IRC colors
std::string ircColor(int fg, const std::string &s, int bg /* -1 = none */);

// theme by cmd (fortune, etc.)
void themeFlavor(const std::string &theme, std::string &head, std::string &tail);

#endif