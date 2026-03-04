/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Channel.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:06 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/04 19:44:28 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */



#ifndef CHANNEL_HPP
# define CHANNEL_HPP

# include <string>  // for Channel names like "#general".
# include <map> // Membership list is a map (fd -> member info).

struct ChannelMember // Info stored per member inside a channel.
{
    bool is_operator; // True if this member is a channel operator.

    ChannelMember() // Default: not an operator.
        : is_operator(false)
    {
    }
};

struct Channel// One IRC channel.
{
    std::string name; // Channel name
    std::map<int, ChannelMember> members; // Map: client fd -> member info.

    Channel()// Default constructor.
    {
    }

    Channel(const std::string& n)  // Constructor with name.
        : name(n)
    {
    }
};

#endif