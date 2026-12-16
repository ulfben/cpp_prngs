#include <rnd/engines/romuduojr.hpp>
#include <rnd/random.hpp>
#include <rnd/seeding.hpp>

int main(){
	rnd::Random<rnd::RomuDuoJr> random{rnd::seed::from_text("installed")};
	return random.next(16u) < 16u ? 0 : 1;
}
