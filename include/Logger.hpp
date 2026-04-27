/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Logger.hpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/20 11:09:13 by lhusarov          #+#    #+#             */
/*   Updated: 2026/04/27 16:50:59 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#pragma once

#include <iostream>

#define LOG_ENABLED 0

#if LOG_ENABLED

#define LOG(x) \
    do { std::cout << x;} while (0)

#else

#define LOG(x) \
    do {} while (0)

#endif
