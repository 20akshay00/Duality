// PondView (in scenes/match.scene.json): what this console shows and plays its own player. Each player has their own
// goal at the bottom of the bottom screen, so player 1's console shows the table from the other side. The
// bodies are at the same places on both consoles; only the sprites here are turned. The node is in the
// group "local_view", so the consoles don't compare it.

#pragma once

#include "match.h"

#include "duality/audio/audio.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/lockstep/local_session.h"

#include <algorithm>

/// Shows the match from the side of this console's player, and plays its sounds.
class PondView : public Node2D
{
    DL_NODE(PondView, Node2D)

public:
    /// The rules, for the goals.
    NodeRef<Match> match;
    /// Player 0's paddle.
    NodeRef<Paddle> paddle0;
    /// Player 1's paddle.
    NodeRef<Paddle> paddle1;
    /// The session, which knows whose console this is.
    NodeRef<LocalSession> session;
    /// Where a shadow falls from what casts it, in pixels.
    Vector2 shadowOffset{4, -4};

    void ready() override
    {
        side_ = session->localPlayer() == 1 ? 1 : 0;
        ownGoals_ = getNode<Label>("OwnGoals");
        otherGoals_ = getNode<Label>("OtherGoals");
        message_ = getNode<Label>("Message");
        hint_ = getNode<Label>("Hint");
        if (side_ == 1)
        {
            getNode<Background2D>("Far")->setTexture(Texture::find("pond_turned_far"));
            getNode<Background2D>("Near")->setTexture(Texture::find("pond_turned_near"));
            const Color own = ownGoals_->color();
            ownGoals_->setColor(otherGoals_->color()); // each in the colour of its paddle
            otherGoals_->setColor(own);
        }
        pieces_[0] = {paddle0.get(), getNode<Sprite2D>("Paddle0"), getNode<Sprite2D>("Paddle0Shadow")};
        pieces_[1] = {paddle1.get(), getNode<Sprite2D>("Paddle1"), getNode<Sprite2D>("Paddle1Shadow")};
        pieces_[2] = {match->puck.get(), getNode<Sprite2D>("Puck"), getNode<Sprite2D>("PuckShadow")};
        match->puck->hitWall.connect<&PondView::onHitWall>(this);
        match->puck->struck.connect<&PondView::onStruck>(this);
        phase_ = match->phase;
        show();
    }

    void process() override // after the bodies moved: this node is the scene's last
    {
        show();
        playPhase();
    }

private:
    struct Piece
    {
        const Node2D *body = nullptr;
        Sprite2D *sprite = nullptr, *shadow = nullptr;
    };

    void onHitWall(fx12 speed) { playHit("bank", speed); }
    void onStruck(fx12 speed) { playHit("strike", speed); }

    // Louder and a little higher the harder the hit, from the puck's side of the screen. A slower touch
    // than 0.4 pixels a frame makes no sound: the puck lying against something touches it every frame.
    void playHit(const char *sound, fx12 speed)
    {
        if (speed < 0.4_fx)
            return;
        const fx12 hard = std::min(speed / 9, fx12(1));
        const fx12 x = table::fromSideOf(side_, match->puck->position).x;
        audio::play(sound, 0.2_fx + hard * 0.8_fx, 0.9_fx + hard * 0.2_fx, (x / table::WIDTH - 0.5_fx) * 1.2_fx);
    }

    // The sound of what the match has just come to.
    void playPhase()
    {
        if (match->phase == phase_)
            return;
        phase_ = match->phase;
        const bool own = match->lastScorer == side_;
        if (phase_ == MatchPhase::Playing)
            audio::play("drop", 0.7_fx);
        else if (phase_ == MatchPhase::Goal)
            audio::play(own ? "goal" : "conceded");
        else
            audio::play(own ? "won" : "lost");
    }

    void show()
    {
        for (Piece &piece : pieces_)
        {
            piece.sprite->position = table::fromSideOf(side_, piece.body->position);
            piece.shadow->position = piece.sprite->position + shadowOffset;
        }
        pieces_[2].sprite->visible = pieces_[2].shadow->visible = match->puck->inPlay;

        ownGoals_->format("%d", side_ == 0 ? match->goals0 : match->goals1);
        otherGoals_->format("%d", side_ == 0 ? match->goals1 : match->goals0);
        const bool own = match->lastScorer == side_;
        message_->visible = match->phase != MatchPhase::Playing;
        hint_->visible = match->phase == MatchPhase::Over;
        if (match->phase == MatchPhase::Goal)
            message_->setText(own ? "Goal!" : "They scored");
        else if (match->phase == MatchPhase::Over)
            message_->setText(own ? "You win" : "You lose");
    }

    Piece pieces_[3];
    int side_ = 0;
    MatchPhase phase_ = MatchPhase::Playing; // the last one heard
    Label *ownGoals_ = nullptr, *otherGoals_ = nullptr, *message_ = nullptr, *hint_ = nullptr;
};
