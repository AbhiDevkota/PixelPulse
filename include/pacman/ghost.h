#ifndef GHOST_H
#define GHOST_H

#include <SFML/Graphics.hpp>
#include <array>
#include <random>
#include <string>

// Direction enum, shared by Pac-Man and the ghosts.
enum class Direction { NONE, UP, DOWN, LEFT, RIGHT };

sf::Vector2i dirDelta(Direction d);
int dirIndex(Direction d);   // texture order: up=0, down=1, left=2, right=3

class Map;

class Ghost {
public:
	Ghost() = default;

	void init(int index, const std::string& name);
	bool loadTextures();                    // texture load wala
	void reset(sf::Vector2f spawnTile, sf::Vector2f homeTile);  // fresh round wala

	// main update wala: animate, move, frighten logic
	void update(float dt, float baseDist, sf::Vector2f pacPos, const Map& map,
	            const std::array<sf::Vector2f, 4>& allGhostPos, std::mt19937& rng);

	void setFrightened(float seconds);      // power pellet wala: ghosts darai dinxa
	void eat();                             // ghost khayo wala: eyes mode

	bool isFrightened() const { return frightened_ > 0.f; }
	float frightenedTime() const { return frightened_; }
	bool isDead() const { return dead_; }
	bool isReviving() const { return reviving_; }
	sf::Vector2f pos() const { return pos_; }

	void render(sf::RenderWindow& window);

private:
	bool centered(sf::Vector2f p) const;    // tile center check wala
	void step(float dist);                  // position update + tunnel wrap wala
	void moveGhost(float dist, sf::Vector2f pac, const Map& map,
	               const std::array<sf::Vector2f, 4>& allGhostPos, std::mt19937& rng);
	Direction bfsToTarget(const Map& map, sf::Vector2f from, sf::Vector2f to) const;  // BFS wala: shortest path to target

	int index_ = 0;
	std::string name_;
	sf::Vector2f pos_{};
	sf::Vector2f spawnTile_{};
	Direction dir_ = Direction::UP;
	bool wasCentered_ = false;
	float animTimer_ = 0.f;
	int animFrame_ = 0;
	float frightened_ = 0.f;
	bool dead_ = false;
	bool reviving_ = false;
	float reviveTimer_ = 0.f;
	sf::Vector2f home_{ 9.f, 9.f };

	std::array<std::array<sf::Texture, 2>, 4> normal_;
	std::array<std::array<sf::Texture, 2>, 4> frightenedTex_;
	std::array<std::array<sf::Texture, 2>, 4> deadTex_;
};

#endif
