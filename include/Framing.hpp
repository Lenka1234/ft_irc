/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Framing.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:52 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:13:48 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef FRAMING_HPP
# define FRAMING_HPP

# include <string>
# include <vector>

class Framing
{
public:
    static std::vector<std::string> extractLines(std::string &inbuf);

    static void enforceLimits(std::string &inbuf);

private:
    Framing();
};

#endif
