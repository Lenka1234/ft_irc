/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   IrcParser.hpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 16:24:47 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:14:24 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#ifndef IRCPARSER_HPP
# define IRCPARSER_HPP

# include <string>
# include <vector>

struct IrcCommand
{
    std::string cmd;
    std::vector<std::string> params;
};

class IrcParser
{
public:
    static IrcCommand parse(const std::string &line);
    static std::string toUpper(const std::string &s);
private:
    IrcParser();
};

#endif
