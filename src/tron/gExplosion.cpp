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

#include "gExplosion.h"
#include "rModel.h"
#include "rRender.h"
#include "rScreen.h"
#include "tInitExit.h"
#include "gWall.h"
#include "gCycle.h"
#include "gImpactAnimation.h"
#include "gStuff.h"
#include "nConfig.h"
#include "eGrid.h"
#include "eTimer.h"
#include "eTeam.h"
#include "tRandom.h"
#include "tMath.h"
#include "eLadderLog.h"
#include "eSoundMixer.h"
#include <algorithm>
#include <cmath>
#ifdef USEPARTICLES
#include "papi.h"
#endif

static tList< gExplosion > sg_Explosions;

static void clamp01(REAL &c)
{
    if (!std::isfinite(c))
        c = 0.5;

    if (c<0)
        c = 0;

    if (c>1)
        c = 1;
}

int	gExplosion::expansionSteps=5;
REAL gExplosion::expansionTime = 0.2f;

static eCoord s_explosionCoord;
static REAL   s_explosionRadius;
static REAL	  s_explosionTime;
static gExplosion * s_holer = 0;

static bool sg_deadlyExplosions = false;
static tSettingItem< bool > sg_deadlyExplosionsSettingItem( "DEADLY_EXPLOSIONS", sg_deadlyExplosions );

static int sg_scoreExplosionOwner = 0;
static tSettingItem< int > sg_scoreExplosionPreySettingItem( "SCORE_EXPLOSION_OWNER", sg_scoreExplosionOwner );

static int sg_scoreExplosion = 0;
static tSettingItem< int > sg_scoreExplosionPredatorSettingItem( "SCORE_EXPLOSION", sg_scoreExplosion );

static eLadderLogWriter sg_deathExplosionWriter( "DEATH_EXPLOSION", true, "player" );

static REAL sg_explosionSpeedFactor = 0;
static nSettingItemWatched< REAL > sg_explosionSpeedFactorSettingItem( "EXPLOSION_RADIUS_SPEED_FACTOR", sg_explosionSpeedFactor, nConfItemVersionWatcher::Group_Bumpy, 22 );

// blow a hole centered at s_explosionCoord with radius s_explosionRadius into wall w
static void S_BlowHoles( eWall * w )
{
    // determine the point closest to s_explosionCoord
    eCoord normal = w->Vec().Conj();
    normal.Normalize();

    eCoord Pos1 = normal.Turn( w->EndPoint(0) - s_explosionCoord );
    eCoord Pos2 = normal.Turn( w->EndPoint(1) - s_explosionCoord );

    tASSERT( fabs( Pos1.y - Pos2.y ) <= fabs( Pos1.y + Pos2.y + .1f ) * .1f );

    REAL alpha = .5f;
    if ( Pos1.x != Pos2.x)
        alpha = Pos1.x / ( Pos1.x - Pos2.x );

    REAL radius = s_explosionRadius * s_explosionRadius - Pos1.y * Pos2.y;

    // wall too far away
    if ( radius < 0 )
        return;

    radius = sqrt( radius );

    // works only for player walls
    gPlayerWall* wall = dynamic_cast<gPlayerWall*>( w );
    if ( ! wall )
        return;

    REAL closestPos = wall->Pos( alpha );

    REAL start = closestPos - radius;
    REAL end = closestPos + radius;

    // only cut away walls that were created before the explosion started
    REAL wallEnd = wall->EndPos();
    REAL wallBeg = wall->BegPos();
    if ( wallEnd <= wallBeg )
    {
        return;
    }
    REAL endAlpha = ( end - wallBeg ) / ( wallEnd - wallBeg );
    // //std::cout << wall->BegTime() << "\n";
    clamp01( endAlpha );
    REAL endHoleTime = wall->Time( endAlpha );
    if ( endHoleTime > s_explosionTime )
    {
        REAL begTime = wall->BegTime();
        REAL endTime = wall->EndTime();
        REAL timeNorm = endTime - begTime;
        if ( timeNorm != 0.0f )
        {
            endAlpha = ( s_explosionTime - begTime ) / timeNorm;
            end = wall->Pos( endAlpha );
        }
    }

    if ( end > start )
    {
        wall->BlowHole ( start, end, s_holer );
    }
}

/*
// synchronize walls affected by explosion
static void S_Sync( eWall * w )
{
	// works only for player walls
	gPlayerWall* wall = dynamic_cast<gPlayerWall*>( w );
	if ( ! wall )
		return;

	wall->RequestSync ();
}
*/

gExplosion::gExplosion(eGrid* grid, const eCoord& pos, REAL time, gRealColor& color, gCycle* owner)
    : eReferencableGameObject(grid, pos, eCoord(0, 0), NULL, true),
      createTime(time),
      visualCreateTime_(std::max(time, REAL(se_GameTime()))),
      expansion(0),
      listID(-1),
      owner_(owner)
{
    radius_ = gCycle::ExplosionRadius() + owner_->Speed() * sg_explosionSpeedFactor;
    impactDirection_ = owner_->Direction();
    if (impactDirection_.NormSquared() < .00001f)
        impactDirection_ = eCoord(1, 0);
    impactDirection_.Normalize();
    impactSpeed_ = owner_->Speed();
#ifndef DEDICATED
    if (sr_hiddenWindow && sg_blacklightVisuals)
        std::cerr << "Legacy impact: received_age=" << se_GameTime() - time
                  << " speed=" << impactSpeed_ << " presentation_start=" << visualCreateTime_ << '\n';
#endif
    eSoundMixer& mixer = eSoundMixer::GetMixer();
    mixer.PushButton(CYCLE_EXPLOSION, *this, 4.0);
    //std::cout << "explosion sound effect\n";
    holeAccountedFor_ = false;

    lastTime = time;
    explosion_r = color.r_;
    explosion_g = color.g_;
    explosion_b = color.b_;
    //std::cout << "about to do sg_Explosions.Add ### Holer: " << owner_->Player()->GetUserName() << " Size: " << radius_ << "\n";
    sg_Explosions.Add( this, listID );
    z=0;
    //std::cout << "explosion constructed\n";
#ifdef USEPARTICLES
    //std::cout << "Using particle explosion\n";
    //    particle_handle_circle = pGenParticleGroups(1, 10);
    //    particle_handle_cylinder = pGenParticleGroups(1, 1000);

    //    pCurrentGroup(particle_handle_circle);
    // Generate particles along a very small line in the nozzle.
    //    pSource(1000, PDSphere(pVec(pos.x, pos.y, 0.3), 0.2));
    //    pCurrentGroup(particle_handle_cylinder);
    // Generate particles along a very small line in the nozzle.
    //    pSource(1000, PDSphere(pVec(Position().x, Position().y, 0.3), 0.2));
#endif

    // add to game object lists
    AddToList();
    //std::cout << "Last line of constructor\n";
}

gExplosion::~gExplosion(){
    sg_Explosions.Remove( this, listID );

    if ( s_explosionRadius > 0 )
    {
        /*
        s_explosionCoord  = pos;
        s_explosionRadius = gCycle::ExplosionRadius()*1.5f;

        grid->ProcessWallsInRange( &S_Sync,
        						   s_explosionCoord,
        						   s_explosionRadius,
        						   this->CurrentFace() );
        */
    }
}

// virtual eGameObject_type type();


bool gExplosion::Timestep(REAL currentTime){
    lastTime=currentTime;
    ////std::cout << "Started timestep\n";

    int currentExpansion = int(REAL( expansionSteps )*((currentTime - createTime)/expansionTime)) + 1;
    if ( currentExpansion > expansionSteps )
        currentExpansion = expansionSteps;

    if ( currentExpansion > expansion )
    {
        expansion = currentExpansion;

        s_explosionCoord  = pos;
        REAL factor = expansion / REAL( expansionSteps );
        s_explosionRadius = this->GetRadius() * sqrt(factor);
        s_explosionTime = currentTime;
        s_holer = this;

        if ( s_explosionRadius > 0 && (currentTime < createTime+4) )
        {
            grid->ProcessWallsInRange( &S_BlowHoles,
                                       s_explosionCoord,
                                       s_explosionRadius,
                                       this->CurrentFace() );

        }

        s_holer = 0;
    }
#ifndef USEPARTICLES

    /*
    	// see every once in a while if all cycles did a turn since the expl was created
    	if ( expansion >= expansionSteps )
    	{
    		currentExpansion = expansionSteps + 1 + int( REAL( expansion ) * ( currentTime - createTime ) );
    	}
    	if ( currentExpansion > expansion )
    	{
    		expansion = currentExpansion;
    		REAL time = createTime + 5.0f;

    		const tList<eGameObject>& gameObjects = this->Grid()->GameObjects();
    		for ( int i = gameObjects.Len() - 1; i>=0; --i )
    		{
    			eGameObject* o = gameObjects( i );

    			gCycle* c = dynamic_cast< gCycle* >( o );
    			if ( c && c->Alive() )
    			{
    				const gPlayerWall* w = c->CurrentWall();

    				if ( !w	|| w->BegTime() < time || w->EndTime() < time )
    				{
    					// c has not made a turn; we need to stay around some more
    					return false;
    				}
    			}
    		}
    	}
    */
    if (currentTime>createTime+4)
        return true;
    else
        return false;
#else
    /*    pCurrentGroup(particle_handle_circle);
    // Set up the state.
    pExplosion(Position().x, Position().y, 0.3, 20.0, 20.0, 1.0);
    //pVelocityD(PDCylinder(pVec(0.0, 0.0, 0.0), pVec(0.0, 0.0, 0.01), 0.01, 0.007));
    pColorD(PDLine(pVec(1.0, 1.0, 1.0), pVec(1.0, 1.0, 1.0)));
    pSize(40.0);
    //pStartingAge(0);

    //pRandomAccel(PDSphere(pVec(Position().x, Position().y, 0.0), 100.0));

    // Bounce particles off the grid floor.
    pBounce(-0.05, 1.0, 0.1, PDDisc(pVec(0, 0, 0), pVec(0, 0, 1), 5000000));

    pKillOld(400.0);

    // Move particles to their new positions.
    pMove();

    // Finished when there are less than 1/10 of the original particles
    if (pGetGroupCount() < 100) {
    pDeleteParticleGroups(particle_handle_circle, particle_handle_circle);
    return true;
    } else
    return false;*/
    //std::cout << "returning from timestep\n";
    if (currentTime>createTime+4)
        return true;
    else
        return false;
#endif
}

void gExplosion::InteractWith( eGameObject *target, REAL time, int recursion )
{
    if ( !sg_deadlyExplosions || s_explosionRadius <= 0 || time > createTime + 0.1 )
        return;
    
    gCycle* cycle = dynamic_cast< gCycle* >( target );
    if (
            cycle &&
            cycle->Alive() &&
            ( cycle->Position() - owner_->Position() ).NormSquared() < s_explosionRadius * s_explosionRadius
        )
    {
        cycle->Kill();
        
        tColoredString cycleName, ownerName;
        cycleName << *cycle->Player() << tColoredString::ColorString(-1,-1,-1);
        ownerName << *owner_->Player() << tColoredString::ColorString(-1,-1,-1);
        
        tOutput message;
        message.SetTemplateParameter( 1, cycleName );
        message.SetTemplateParameter( 2, ownerName );
        message << "$player_dead_explosion";
        
        sn_ConsoleOut( message );
        
        sg_deathExplosionWriter << cycle->Player()->GetUserName() << owner_->Player()->GetUserName();
        sg_deathExplosionWriter.write();
        
        // Apply scoring
        if ( eTeam::Enemies( owner_->Team(), cycle->Player() ) )
        {
            owner_->Player()->AddScore( sg_scoreExplosionOwner, tOutput(), tOutput() );
            cycle->Player()->AddScore( sg_scoreExplosion, tOutput(), tOutput() );
        }
    }
        
}

eGameObject::ePassEdgeResult gExplosion::PassEdge(const eWall *,REAL ,REAL ,int){return eContinue;}

void gExplosion::Kill(){
    createTime=lastTime-100;
    visualCreateTime_ = createTime;
}

bool gExplosion::AccountForHole()
{
    bool ret = !holeAccountedFor_;
    holeAccountedFor_ = true;
    return ret;
}

void gExplosion::OnNewWall( eWall* w )
{
    for ( int i = sg_Explosions.Len() - 1; i>=0; --i )
    {
        const gExplosion* e = sg_Explosions(i);
        if ( e->expansion >= expansionSteps )
        {
            // e is a already completed explosion
            s_explosionCoord  = e->pos;
            s_explosionRadius = e->GetRadius();
            s_explosionTime = e->createTime;

            S_BlowHoles( w );
        }
    }
}

static tArray<Vec3> expvec;

static void init_exp(){
    int i=0;
    expvec[i++]=Vec3(0,0,1);
    expvec[i++]=Vec3(0,1,1);
    expvec[i++]=Vec3(0,-1,1);
    expvec[i++]=Vec3(1,0,1);
    expvec[i++]=Vec3(-1,0,1);
    expvec[i++]=Vec3(1,1,1);
    expvec[i++]=Vec3(-1,1,1);
    expvec[i++]=Vec3(1,-1,1);
    expvec[i++]=Vec3(-1,-1,1);

    const REAL fak=7;

    tRandomizer & randomizer = tRandomizer::GetInstance();

    for (int j=i;j<40;j++){
        expvec[i++]=Vec3(fak*( randomizer.Get() -.5f ),
                         fak*( randomizer.Get() -.5f ),
                         1);
        //        expvec[i++]=Vec3(fak*(rand()/static_cast<REAL>(RAND_MAX)-.5f),
        //                         fak*(rand()/static_cast<REAL>(RAND_MAX)-.5f),
        //                         1);
    }

    for (int k=expvec.Len()-1;k>=0;k--)
        expvec[k]=expvec[k]*(1/expvec[k].Norm());
}

static tInitExit ie_exp(&init_exp);

bool sg_crashExplosion = true;
bool sg_crashExplosionHud = true;

#ifndef DEDICATED
namespace
{
class ExplosionVisualState
{
public:
    explicit ExplosionVisualState(bool world)
    {
        RenderEnd();
        glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT |
                     GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT | GL_LINE_BIT |
                     GL_POLYGON_BIT | GL_LIGHTING_BIT);
#ifdef HAVE_GLEW
        if (GLEW_VERSION_2_0)
        {
            glGetIntegerv(GL_CURRENT_PROGRAM, &program_);
            glUseProgram(0);
        }
        if (GLEW_VERSION_1_3)
        {
            glGetIntegerv(GL_ACTIVE_TEXTURE, &texture_);
            GLint units = 1;
            glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
            for (GLint unit = 0; unit < units; ++unit)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glDisable(GL_TEXTURE_1D);
                glDisable(GL_TEXTURE_2D);
                glDisable(GL_TEXTURE_3D);
                glDisable(GL_TEXTURE_CUBE_MAP);
            }
            glActiveTexture(GL_TEXTURE0);
        }
        if (GLEW_VERSION_1_4)
            glBlendEquation(GL_FUNC_ADD);
#endif
        glDisable(GL_TEXTURE_1D);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_LINE_SMOOTH);
        glDisable(GL_POLYGON_OFFSET_FILL);
        if (world)
            glEnable(GL_DEPTH_TEST);
        else
            glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glShadeModel(GL_SMOOTH);
        glLineWidth(1.25f);
    }
    ~ExplosionVisualState()
    {
        RenderEnd();
        glPopAttrib();
#ifdef HAVE_GLEW
        if (GLEW_VERSION_2_0)
            glUseProgram(program_);
        if (GLEW_VERSION_1_3)
            glActiveTexture(texture_);
#endif
    }

private:
#ifdef HAVE_GLEW
    GLint program_ = 0, texture_ = GL_TEXTURE0;
#endif
};
} // namespace

void gExplosion::Render(const eCamera *cam){
    if (sg_blacklightVisuals && !sg_MoviePack())
    {
        REAL age = se_GameTime() - visualCreateTime_;
        if (!sg_crashExplosion || !std::isfinite(age) || age < 0 || age >= gImpactAnimation::Duration)
            return;
        ExplosionVisualState state(true);
        REAL r = explosion_r, g = explosion_g, b = explosion_b;
        clamp01(r);
        clamp01(g);
        clamp01(b);

        // Let the initial light run along the broken inlays on the bike,
        // then contract to glints on the individual pieces.
        REAL const whiteHeat = std::max(REAL(0), 1.f - age / .45f);
        // A very short, local ion flash replaces the arena-spanning spokes.
        // World-space planes also work under the mirrored scene transform.
        if (age < .30f)
        {
            REAL fade = 1 - age / .30f;
            REAL radius = .36f + 1.17f * (1 - std::exp(-age * 17.f));
            for (int plane = 0; plane < 3; ++plane)
            {
                BeginTriangleFan();
                glColor4f(r * .32f + .68f, g * .32f + .68f, b * .32f + .68f, .95f * fade);
                glVertex3f(pos.x, pos.y, .55f);
                glColor4f(r, g, b, 0);
                for (int point = 0; point <= 16; ++point)
                {
                    REAL angle = point * (6.2831853f / 16);
                    REAL a = radius * std::cos(angle), c = radius * std::sin(angle);
                    glVertex3f(pos.x + (plane == 2 ? 0 : a), pos.y + (plane == 0 ? c : plane == 2 ? a
                                                                                                  : 0),
                               plane == 0 ? .55f : std::max(REAL(.012f), REAL(.55f + c)));
                }
                RenderEnd();
            }
        }

        // Feather both sides of each pulse. A hard inside edge reads as
        // a dark disc when the camera faces the wall head-on.
        auto pulse = [&](bool upright, REAL radius, REAL outer, REAL strength)
        {
            REAL const white = upright ? .50f : .30f;
            for (REAL width : {REAL(-.42f), outer})
            {
                REAL const edge = std::max(REAL(0), radius + width);
                BeginTriangleStrip();
                for (int i = 0; i <= 64; ++i)
                {
                    REAL const angle = i * (6.2831853f / 64);
                    REAL const c = std::cos(angle), s = std::sin(angle);
                    auto point = [&](REAL distance)
                    {
                        if (upright)
                            glVertex3f(pos.x - impactDirection_.y * distance * c,
                                       pos.y + impactDirection_.x * distance * c, .55f + distance * s);
                        else
                            glVertex3f(pos.x + distance * c, pos.y + distance * s, .022f);
                    };
                    glColor4f(r + (1 - r) * white, g + (1 - g) * white, b + (1 - b) * white, strength);
                    point(radius);
                    glColor4f(r, g, b, 0);
                    point(edge);
                }
                RenderEnd();
            }
        };
        if (age < .42f)
        {
            REAL const u = age / .42f;
            pulse(true, .12f + 1.85f * std::sqrt(u), .18f, .32f * (1 - u) * (1 - u));
        }
        if (age < .52f)
        {
            REAL const u = age / .52f;
            pulse(false, .16f + 2.6f * std::sqrt(u), .09f + .14f * u, .25f * (1 - u) * (1 - u));
        }

        // The body breaks into solid, tumbling facets.
        // Hashes are local constants: adding a visual never advances game RNG.
        // Sampling from absolute age makes both render passes and all FPS agree.
        eCoord heading = impactDirection_;
        REAL modelScale = .5f * sg_LightcycleScale();
        gImpactAnimation::RimFragment rims[gImpactAnimation::RimFragmentCount];
        REAL rimRotation[gImpactAnimation::RimFragmentCount][6];
        REAL const halfSpan = .24085f;
        REAL phaseCos[7], phaseSin[7];
        for (int i = 0; i <= 6; ++i)
        {
            REAL phase = -halfSpan + 2 * halfSpan * i / 6;
            phaseCos[i] = std::cos(phase);
            phaseSin[i] = std::sin(phase);
        }
        for (unsigned i = 0; i < gImpactAnimation::RimFragmentCount; ++i)
        {
            auto& f = rims[i];
            f = gImpactAnimation::SampleRim(i, age, impactSpeed_, modelScale);
            rimRotation[i][0] = std::cos(f.angle);
            rimRotation[i][1] = std::sin(f.angle);
            rimRotation[i][2] = std::cos(f.pitch);
            rimRotation[i][3] = std::sin(f.pitch);
            rimRotation[i][4] = std::cos(f.roll);
            rimRotation[i][5] = std::sin(f.roll);
        }
        auto rimVertex = [&](unsigned index, int point, REAL radialOffset, REAL depth)
        {
            auto const& piece = rims[index];
            REAL const* rotation = rimRotation[index];
            REAL ca = rotation[0], sa = rotation[1], cp = rotation[2], sp = rotation[3], cr = rotation[4], sr = rotation[5];
            REAL radius = piece.radius + radialOffset;
            REAL x = radius * (ca * phaseCos[point] - sa * phaseSin[point]) - piece.radius * ca;
            REAL z = radius * (sa * phaseCos[point] + ca * phaseSin[point]) - piece.radius * sa;
            REAL forward = x * cp + z * sp, up = -x * sp + z * cp;
            REAL across = depth * cr - up * sr;
            up = depth * sr + up * cr;
            forward += piece.along;
            across += piece.across;
            glVertex3f(pos.x + heading.x * forward - heading.y * across,
                       pos.y + heading.y * forward + heading.x * across,
                       std::max(REAL(.012f), REAL(piece.height + up)));
        };
        struct Shard
        {
            REAL x, y;
            gImpactAnimation::Fragment shape;
        } fragments[gImpactAnimation::FragmentCount];
        unsigned fragmentCount = 0;
        for (unsigned i = 0; i < gImpactAnimation::FragmentCount; ++i)
        {
            auto const f = gImpactAnimation::Sample(i, age, impactSpeed_);
            if (!f.Active())
                continue;
            fragments[fragmentCount++] = {pos.x + heading.x * f.along - heading.y * f.across,
                                          pos.y + heading.y * f.along + heading.x * f.across, f};
        }
        // The brightest shell pieces cast light onto the track. Spread the
        // footprint as the piece rises, conserving its integrated intensity.
        static float const ring[8][2] = {
            {1, 0}, {.707f, .707f}, {0, 1}, {-.707f, .707f}, {-1, 0}, {-.707f, -.707f}, {0, -1}, {.707f, -.707f}};
        bool const localImage = !sr_fastRender && sr_alphaBlend && !sr_floorMirror && sr_floorDetail == rFLOOR_TEXTURE;
        BeginTriangles();
        for (unsigned i = 0; i < fragmentCount; ++i)
        {
            auto const& piece = fragments[i];
            if (localImage)
            {
                // A dim image of the actual tumbling triangular face. Full
                // scene mirrors already show these pieces below the floor.
                auto const& shard = piece.shape;
                float const energy = gImpactAnimation::ReflectedGlow(shard.glow, shard.height);
                if (energy > 0)
                {
                    glColor4f(r, g, b, energy);
                    for (unsigned k : {0u, 1u, 2u})
                    {
                        auto const& v = shard.corner[k];
                        glVertex3f(piece.x + v.x, piece.y + v.y, -shard.height - v.z);
                    }
                }
            }
            REAL const heat = std::max(0.f, piece.shape.glow - .68f);
            if (heat <= 0)
                continue;
            REAL const radius = .61f + .71f * piece.shape.height;
            REAL const power = (.20f + .10f * whiteHeat) * heat / (radius * radius);
            for (int k = 0; k < 8; ++k)
            {
                glColor4f(r, g, b, power);
                glVertex3f(piece.x, piece.y, .016f);
                glColor4f(r, g, b, 0);
                for (int end = k; end <= k + 1; ++end)
                    glVertex3f(piece.x + radius * ring[end % 8][0], piece.y + radius * ring[end % 8][1], .016f);
            }
        }
        RenderEnd();
        auto vertex = [](Shard const& piece, unsigned corner)
        {
            auto const& v = piece.shape.corner[corner];
            glVertex3f(piece.x + v.x, piece.y + v.y, piece.shape.height + v.z);
        };
        // The two shallow caps share a triangular perimeter. Reverse the
        // winding on the underside so the same shape works in the mirror.
        static unsigned const faces[6][3] = {
            {0, 1, 3}, {1, 2, 3}, {2, 0, 3}, {1, 0, 4}, {2, 1, 4}, {0, 2, 4}};
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
        glShadeModel(GL_FLAT);
        // Bias solid faces slightly behind their edges; the luminous pass keeps
        // depth testing and cannot shine through the back of an opaque fragment.
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.f, 1.f);
        BeginTriangles();
        for (unsigned i = 0; i < fragmentCount; ++i)
        {
            auto const& piece = fragments[i];
            auto const& shard = piece.shape;
            for (auto const& face : faces)
            {
                auto const& a = shard.corner[face[0]];
                auto const& c = shard.corner[face[1]];
                auto const& d = shard.corner[face[2]];
                float const ux = c.x - a.x, uy = c.y - a.y, uz = c.z - a.z;
                float const vx = d.x - a.x, vy = d.y - a.y, vz = d.z - a.z;
                float const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
                float const inv = 1.f / std::sqrt(std::max(1e-24f, nx * nx + ny * ny + nz * nz));
                float const key = std::max(0.f, (nx * .45f - ny * .32f + nz * .83f) * inv);
                float const fill = std::max(0.f, (-nx * .64f + ny * .31f + nz * .70f) * inv);
                float const shade = (.16f + .60f * key + .24f * fill) * shard.fade;
                // A bevel briefly catches a cool reflection as it turns.
                // The fracture itself retains the bike colour as it cools.
                float const specular = key * key * key * key;
                float const glint = specular * specular * .67f * shard.fade
                                  + whiteHeat * shard.glow * shard.glow * .93f;
                float const light = (.37f + .71f * key + .15f * fill) * shard.glow;
                glColor4f(.05f * shade + r * light + .71f * glint,
                          .09f * shade + g * light + .90f * glint,
                          .13f * shade + b * light + glint, 1);
                for (unsigned corner : face)
                    vertex(piece, corner);
            }
        }
        RenderEnd();

        // Curved shell pieces keep the wheel silhouette briefly recognizable.
        // Their solid bands occlude the far-side light, including in the mirror.
        glDisable(GL_CULL_FACE);
        BeginQuads();
        for (unsigned i = 0; i < gImpactAnimation::RimFragmentCount; ++i)
        {
            auto const& piece = rims[i];
            if (!piece.Active())
                continue;
            REAL width = .050f * modelScale, depth = .018f * modelScale;
            for (int section = 0; section < 6; ++section)
            {
                for (int side = -1; side <= 1; side += 2)
                {
                    REAL shade = side > 0 ? .80f : .55f;
                    glColor4f((.025f + r * .055f * piece.fade) * shade,
                              (.035f + g * .055f * piece.fade) * shade,
                              (.045f + b * .055f * piece.fade) * shade, 1);
                    rimVertex(i, section, -width, side * depth);
                    rimVertex(i, section + 1, -width, side * depth);
                    rimVertex(i, section + 1, width, side * depth);
                    rimVertex(i, section, width, side * depth);
                    REAL const rimLight = .38f * piece.fade;
                    glColor4f(.035f + r * rimLight, .046f + g * rimLight, .055f + b * rimLight, 1);
                    rimVertex(i, section, side * width, -depth);
                    rimVertex(i, section + 1, side * width, -depth);
                    rimVertex(i, section + 1, side * width, depth);
                    rimVertex(i, section, side * width, depth);
                }
            }
            for (int end = 0; end <= 6; end += 6)
            {
                glColor4f(.025f, .033f, .040f, 1);
                rimVertex(i, end, -width, -depth);
                rimVertex(i, end, width, -depth);
                rimVertex(i, end, width, depth);
                rimVertex(i, end, -width, depth);
            }
        }
        RenderEnd();

        glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glShadeModel(GL_SMOOTH);
        BeginQuads();
        for (unsigned i = 0; i < gImpactAnimation::RimFragmentCount; ++i)
        {
            auto const& piece = rims[i];
            if (!piece.Active())
                continue;
            REAL fade = piece.fade;
            for (int glow = 0; glow < 2; ++glow)
            {
                REAL width = (glow ? .025f : .075f) * modelScale;
                REAL alpha = (glow ? .82f : .12f) * fade;
                REAL hot = glow ? .48f : .05f;
                glColor4f(r + (1 - r) * hot, g + (1 - g) * hot, b + (1 - b) * hot, alpha);
                for (int section = 0; section < 6; ++section)
                {
                    for (int side = -1; side <= 1; side += 2)
                    {
                        REAL depth = side * (.018f * modelScale + .002f);
                        rimVertex(i, section, -width, depth);
                        rimVertex(i, section + 1, -width, depth);
                        rimVertex(i, section + 1, width, depth);
                        rimVertex(i, section, width, depth);
                    }
                }
            }
        }
        RenderEnd();
        // Soft light around the hottest tips follows their exact 3D positions.
        // A single batch of camera-facing fans keeps the halo local, even
        // when the projected edges become smaller than one pixel.
        GLfloat view[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, view);
        REAL disk[8][3];
        for (int k = 0; k < 8; ++k)
            for (int axis = 0; axis < 3; ++axis)
                disk[k][axis] = view[4 * axis] * ring[k][0] + view[4 * axis + 1] * ring[k][1];
        BeginTriangles();
        for (unsigned i = 0; i < fragmentCount; ++i)
        {
            auto const& piece = fragments[i];
            auto const& shard = piece.shape;
            if (shard.glow < .56f)
                continue;
            auto const& tip = shard.corner[1];
            REAL const x = piece.x + tip.x, y = piece.y + tip.y, z = shard.height + tip.z;
            REAL const heat = (shard.glow - .56f) / .44f;
            REAL const radius = .048f + (.11f + .065f * whiteHeat) * heat;
            for (int k = 0; k < 8; ++k)
            {
                REAL const hot = .16f + .71f * whiteHeat;
                glColor4f(r + (1 - r) * hot, g + (1 - g) * hot, b + (1 - b) * hot, .76f * heat);
                glVertex3f(x, y, z);
                glColor4f(r, g, b, 0);
                for (int corner : {k, (k + 1) % 8})
                {
                    auto const& v = disk[corner];
                    glVertex3f(x + radius * v[0], y + radius * v[1], std::max(REAL(.012f), z + radius * v[2]));
                }
            }
        }
        RenderEnd();
        // A single glowing cut tapers into two tips.
        BeginLines();
        for (unsigned i = 0; i < fragmentCount; ++i)
        {
            auto const& piece = fragments[i];
            auto const& shard = piece.shape;
            float const glint = shard.glow * shard.glow;
            float const hot = .12f + .70f * glint;
            for (unsigned tip : {0u, 2u})
            {
                glColor4f(r + (1 - r) * hot, g + (1 - g) * hot, b + (1 - b) * hot, shard.glow);
                vertex(piece, 1);
                glColor4f(r, g, b, (tip ? .06f : .55f) * shard.glow);
                vertex(piece, tip);
            }
        }
        RenderEnd();

        BeginTriangles();
        int count = std::min(40, expvec.Len());
        for (int i = 0; i < count; ++i)
        {
            REAL life = .62f + .055f * (i % 7);
            if (age >= life)
                continue;
            REAL remaining = 1 - age / life;
            REAL fade = remaining * remaining;
            REAL nx = expvec[i].x[0], ny = expvec[i].x[1], nz = expvec[i].x[2];
            REAL radius = (.12f + 2.8f * (1 - std::exp(-age * 2.9f))) * (.70f + .05f * (i % 7));
            REAL x = pos.x + nx * radius, y = pos.y + ny * radius;
            REAL z = std::max(REAL(.025f), REAL(.18f + nz * (.35f + 1.6f * age) - 1.2f * age * age));
            REAL angle = i * 2.3999632f + age * (4 + i % 5);
            REAL width = (.035f + .012f * (i % 3)) * (.65f + .35f * remaining);
            REAL length = (.075f + .035f * (i % 4)) * (.65f + .35f * remaining);
            REAL sx = std::cos(angle) * width, sy = std::sin(angle) * width;
            // Small tumbling triangular pieces, not long rays from the origin.
            glColor4f(r, g, b, .90f * fade);
            glVertex3f(x + nx * length, y + ny * length, z + nz * length);
            glColor4f(r * .45f, g * .45f, b * .45f, .48f * fade);
            glVertex3f(x + sx, y + sy, z + .45f * width);
            glVertex3f(x - sx, y - sy, std::max(REAL(.012f), z - .45f * width));
        }
        RenderEnd();
        BeginLines();
        for (int i = 0; i < count; ++i)
        {
            REAL life = .62f + .055f * (i % 7);
            if (age >= life)
                continue;
            REAL fade = 1 - age / life;
            REAL radius = (.12f + 2.8f * (1 - std::exp(-age * 2.9f))) * (.70f + .05f * (i % 7));
            REAL x = pos.x + expvec[i].x[0] * radius, y = pos.y + expvec[i].x[1] * radius;
            REAL z = std::max(REAL(.025f), REAL(.18f + expvec[i].x[2] * (.35f + 1.6f * age) - 1.2f * age * age));
            REAL tail = .035f + .10f * fade;
            glColor4f(r, g, b, .80f * fade * fade);
            glVertex3f(x, y, z);
            glColor4f(r, g, b, 0);
            glVertex3f(x - expvec[i].x[0] * tail, y - expvec[i].x[1] * tail,
                       std::max(REAL(.012f), z - expvec[i].x[2] * tail));
        }
        return;
    }
    //std::cout << "Starting render\n";
#ifdef USEPARTICLES
    /*if(sg_crashExplosion){
        ModelMatrix();
        glPushMatrix();
        pCurrentGroup(particle_handle_circle);
        int cnt = (int)pGetGroupCount();
        if(cnt < 1) return;

        float *ptr;
        size_t flstride, pos3Ofs, posB3Ofs, size3Ofs, vel3Ofs, velB3Ofs, color3Ofs, alpha1Ofs, age1Ofs;

        cnt = (int)pGetParticlePointer(ptr, flstride, pos3Ofs, posB3Ofs,
            size3Ofs, vel3Ofs, velB3Ofs, color3Ofs, alpha1Ofs, age1Ofs);
        if(cnt < 1) return;

        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(4, GL_FLOAT, int(flstride) * sizeof(float), ptr + color3Ofs);

        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, int(flstride) * sizeof(float), ptr + pos3Ofs);

        glDrawArrays(GL_POINTS, 0, cnt);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glPopMatrix();
    }*/
#else
    if (sg_crashExplosion){
        REAL a1=(lastTime-createTime)+.01f;//+.2;
        REAL e=a1-1;

        if (e<0) e=0;

        REAL fade=(2-a1);
        if (fade<0) fade=0;
        if (fade>1) fade=1;

        a1*=100;
        e*=100;

        ModelMatrix();
        glPushMatrix();
        glTranslatef(pos.x,pos.y,0);

        //glDisable(GL_TEXTURE);
        glDisable(GL_TEXTURE_2D);

        glColor4f(explosion_r,explosion_g,explosion_b,fade);
        BeginLines();
        for (int i=expvec.Len()-1;i>=0;i--){
            glVertex3f(a1*expvec[i].x[0],a1*expvec[i].x[1],a1*expvec[i].x[2]);
            glVertex3f( e*expvec[i].x[0], e*expvec[i].x[1], e*expvec[i].x[2]);
        }
        RenderEnd();
        glPopMatrix();
    }
    /*
    if(sr_alphaBlend)
    for(int i=2;i>=0;i--){
    REAL age=a1-i*.1;
    if (0<age && age<.5){
    REAL alpha=(3-i)*.5*(1-age*2)*(1-age*2);
    glColor4f(r,g,b,alpha);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(pos.x,pos.y,age*pow((age+1),3)*(age+.5)*100);
    y

    GLUquadricObj* q= gluNewQuadric();

    gluSphere(q,(age*pow((age+1),3)*(age+.5))*100,5,5);

    gluDeleteQuadric( q );

    glPopMatrix();
    }
    }
    */
#endif
    //std::cout << "Finishing render\n";
}

void gExplosion::Render2D(tCoord scale) const {
#ifndef DEDICATED
    if (sg_blacklightVisuals && !sg_MoviePack())
    {
        REAL age = lastTime - createTime;
        if (!sg_crashExplosionHud || !std::isfinite(age) || age < 0 || age >= .75f)
            return;
        ExplosionVisualState state(false);
        REAL r = explosion_r, g = explosion_g, b = explosion_b;
        clamp01(r);
        clamp01(g);
        clamp01(b);
        REAL fade = 1 - age / .75f;
        REAL pulse = .25f + .55f * (1 - fade);
        REAL sx = std::isfinite(scale.x) ? std::max(REAL(.4f), std::min(REAL(2.4f), REAL(std::fabs(scale.x)))) : 1;
        REAL sy = std::isfinite(scale.y) ? std::max(REAL(.4f), std::min(REAL(2.4f), REAL(std::fabs(scale.y)))) : 1;
        glColor4f(r, g, b, .90f * fade * fade);
        BeginLineLoop();
        for (int point = 0; point < 32; ++point)
        {
            REAL angle = point * (6.2831853f / 32);
            glVertex2f(pos.x + sx * pulse * std::cos(angle), pos.y + sy * pulse * std::sin(angle));
        }
        return;
    }
    if(sg_crashExplosionHud){
        REAL a1=(lastTime-createTime)+.01f;//+.2;
        REAL e=a1-1;

        if (e<0) e=0;

        REAL fade=(2-a1);
        if (fade<0) fade=0;
        if (fade>1) fade=1;

        a1*=100;
        e*=100;

        ModelMatrix();
        glPushMatrix();
        glTranslatef(pos.x,pos.y,0);

        glDisable(GL_TEXTURE_2D);

        glColor4f(explosion_r,explosion_g,explosion_b,fade);
        BeginLines();
        for(int i=expvec.Len()-1;i>=0;i--){
            glVertex2f(a1*expvec[i].x[0],a1*expvec[i].x[1]);
            glVertex2f( e*expvec[i].x[0], e*expvec[i].x[1]);
        }
        RenderEnd();
        glPopMatrix();
    }
#endif
    //std::cout << "Finishing render\n";
}

#if 0
void gExplosion::SoundMix(Sint16 *dest,unsigned int len,
                          int viewer,REAL rvol,REAL lvol, REAL dopplerPitch){
#ifndef HAVE_LaIBSDL_MIXER
    sound.Mix(dest,len,viewer,rvol*4,lvol*4, dopplerPitch);
#endif
}
#endif

#endif

void gExplosion::OnRemoveFromGame()
{
    // remove from list to avoid costy checks whenever a new wall appears
    sg_Explosions.Remove( this, listID );

    // delegate to base
    eReferencableGameObject::OnRemoveFromGame();
}
