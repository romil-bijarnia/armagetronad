/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

***************************************************************************

*/

#include "cockpit/cLabel.h"

#ifndef DEDICATED

#include "rFont.h"
#include "rRender.h"
#include "rScreen.h"
#include <cmath>
#include <numeric>

namespace cWidget {

bool Label::Process(tXmlParser::node cur) {
    if (cur.IsOfType("Face"))
        preserveAspect_ = cur.GetProp("preserveAspect") == "true";
    if (
        WithTable       ::Process(cur) ||
        WithCoordinates ::Process(cur) ||
        WithCaption     ::Process(cur))
        return true;
    else {
        DisplayError(cur);
        return false;
    }
}

void Label::Render()
{
    // The cockpit viewport is square. Text is measured in full-screen
    // coordinates, so use the actual pixel height when rasterizing glyphs
    // and undo the viewport stretch when drawing them. Old faces opt out.
    bool const align = preserveAspect_ && sr_screenHeight > 0 && sr_screenWidth > 0;
    float const aspect = align ? float(sr_screenWidth) / sr_screenHeight : 1.f;
    float const fontHeight = m_size.y * aspect;
    float const topY = m_position.y * aspect;
    if (aspect != 1.f)
    {
        glPushMatrix();
        glScalef(1, 1 / aspect, 1);
    }

    auto drawText = [align, aspect, fontHeight](tCoord pos, tString const &text)
    {
        if (align)
        {
            float const x = (pos.x + 1.f) * sr_screenWidth * .5f;
            pos.x += (std::round(x) - x) * 2.f / sr_screenWidth;
        }
        rTextField field(pos.x, pos.y, fontHeight, sr_fontCockpit);
        if (align)
        {
            // FTGL draws from the baseline after the field applies its minimum height.
            float const y = (pos.y + aspect - field.GetCHeight()) * sr_screenHeight * .5f;
            field.SetTop(pos.y + (std::round(y) - y) * 2.f / sr_screenHeight);
        }
        field << text;
    };

    std::deque<std::deque<tString> > contents;
    unsigned maxlen = 0;
    {
        for(std::deque<std::deque<std::deque<tValue::Set> > >::iterator i(m_table.begin()); i!=m_table.end(); ++i) {
            if(i->size() > maxlen) maxlen = i->size();
        }
    }
    std::deque<float> coloumns(maxlen, 0.); //max widths
    {
        for(std::deque<std::deque<std::deque<tValue::Set> > >::iterator i(m_table.begin()); i!=m_table.end(); ++i) {
            contents.push_back(std::deque<tString>());
            std::deque<float>::iterator m(coloumns.begin());
            for(std::deque<std::deque<tValue::Set> >::iterator j(i->begin()); j!=i->end(); ++j, ++m) {
                tColoredString result;
                for(std::deque<tValue::Set>::iterator k(j->begin()); k!=j->end(); ++k) {
                    result += k->GetVal().GetString();
                }
                float size = rTextField::GetTextLength(result, fontHeight, true);
                if(size > *m) {
                    *m = size;
                }
                contents.back().push_back(result);
            }
        }
    }
    if(m_captionloc != off) {
        int height = m_table.size();
        float width = std::accumulate(coloumns.begin(), coloumns.end(), float()) + (maxlen - 1)*m_size.x;

        tCoord captionloc(m_position.x + (width - rTextField::GetTextLength(m_caption, fontHeight)) / 2., 0);
        if(m_captionloc == top) {
            captionloc.y = topY + fontHeight;
        } else if(m_captionloc) {
            captionloc.y = topY - height * fontHeight;
        }
        drawText(captionloc, m_caption);
    }

    tCoord pos(0., topY);
    //now displaying the results
    {
        for(std::deque<std::deque<tString> >::iterator i(contents.begin()); i != contents.end(); ++i) {
            pos.x = m_position.x;
            std::deque<float>::iterator m(coloumns.begin());
            for(std::deque<tString>::iterator j(i->begin()); j != i->end(); ++j, ++m) {
                drawText(pos, *j);
                pos.x += *m+m_size.x;
            }
            pos.y -= fontHeight;
        }
    }
    if (aspect != 1.f)
        glPopMatrix();
}

}

#endif
