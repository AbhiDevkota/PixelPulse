#ifndef MAP_H
#define MAP_H

#include <SFML/Graphics.hpp>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// Map — maze grid wala: tile coords use garxa, pixel render garxa (px = tile*TILE)
class Map {
public:
	static constexpr int   COLS = 19;
	static constexpr int   ROWS = 21;
	static constexpr float TILE = 22.f;   // sprite tiles 22x22
	static constexpr float HUD = 40.f;    // HUD strip height (top)

	enum class Eat { None, Dot, Power };

	Map() = default;

	// texture load wala (walls + edibles)
	bool loadTextures();

	// seed wala: fresh maze template generate garxa
	void loadGenerated(uint32_t seed);

	// reset wala: pellets + spawns fresh garxa
	void reset();

	// ---- live grid queries wala ----
	char tileChar(int c, int r) const;
	bool isWall(int c, int r) const;          // pacman block garxa (walls + ghost door)
	bool isWallForGhost(int c, int r) const;  // ghost lai door allowed
	bool isGhostHouse(int c, int r) const;    // ghost house interior wala

	// pellet khane wala: grid bata hatauna + count update
	Eat consume(int c, int r);
	int pelletsRemaining() const { return pellets_; }

	// ---- spawn info (tile units) wala ----
	sf::Vector2f pacSpawn() const { return pacSpawn_; }
	const std::array<sf::Vector2f, 4>& ghostSpawns() const { return ghostSpawns_; }
	sf::Vector2f ghostHome() const { return ghostHome_; }

	void render(sf::RenderWindow& window);

	// tile -> pixel wala (HUD offset samet), sabai entities le use garxa
	static sf::Vector2f toPixel(sf::Vector2f tile) {
		return { tile.x * TILE, tile.y * TILE + HUD };
	}

private:
	std::vector<std::string> mapData_;   // original template
	std::vector<std::string> grid_;      // live state (pellets khako etc)
	int pellets_ = 0;

	sf::Vector2f pacSpawn_{ 9.f, 16.f };
	std::array<sf::Vector2f, 4> ghostSpawns_{};   // blinky, inky, pinky, clyde
	sf::Vector2f ghostHome_{ 9.f, 9.f };

	std::unordered_map<std::string, sf::Texture> textures_;
	std::unordered_map<char, std::string> wallMap_;

	void drawSprite(sf::RenderWindow& window, const std::string& key, sf::Vector2f pixel);
};

#endif
