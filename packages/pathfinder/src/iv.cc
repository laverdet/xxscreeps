#include <napi_js_initialize.h>
import auto_js;
import isolated_vm;
import napi_js;
import screeps;
import std;
import util;
using namespace screeps;
using namespace std::string_view_literals;
namespace napi = js::napi;

constexpr auto k_max_rooms = 64;

constexpr auto string_literals = std::tuple{
	"cost"sv,
	"incomplete"sv,
	"ops"sv,
	"path"sv,
	"pos"sv,
	"range"sv,
	"room"sv,
	"terrain"sv,
};

// napi environment (string table) and callback type
class environment
		: public napi::environment,
			public napi::string_table<string_literals> {
	public:
		using lock = js::napi::environment_lock_witness_of<environment>;
		using js::napi::environment::environment;
};

class napi_room_callback {
	public:
		napi_room_callback() = default;
		explicit napi_room_callback(const environment::lock& lock, napi::local_of<js::function_tag> maybe_room_callback) :
				lock_{&lock},
				maybe_room_callback{maybe_room_callback} {}

		auto operator()(room_location_t room) -> room_callback_result_type {
			if (maybe_room_callback) {
				return maybe_room_callback->call<room_callback_result_type>(*lock_, room);
			} else {
				return js::undefined{};
			}
		}

	private:
		const environment::lock* lock_{};
		napi::local_of<js::function_tag> maybe_room_callback;
};

// @isolated-vm/experimental callback type
class isolated_vm_room_callback {
	public:
		isolated_vm_room_callback() = default;
		explicit isolated_vm_room_callback(const isolated_vm::runtime_lock& lock, isolated_vm::local_of<js::function_tag> maybe_room_callback) :
				lock_{&lock},
				maybe_room_callback{maybe_room_callback} {}

		auto operator()(room_location_t room) -> room_callback_result_type {
			if (maybe_room_callback) {
				return maybe_room_callback->call<room_callback_result_type>(*lock_, room);
			} else {
				return js::undefined{};
			}
		}

	private:
		const isolated_vm::runtime_lock* lock_{};
		isolated_vm::local_of<js::function_tag> maybe_room_callback;
};

auto check_termination() -> void {}

template <class Callback>
using pathfinder_stack_type =
	resource_recursion_stack<
		pathfinder<check_termination, Callback, k_max_rooms>,
		pathfinder<check_termination, Callback, 1>>;

template <class Callback>
pathfinder_stack_type<Callback> pathfinders;

template thread_local pathfinder_stack_type<napi_room_callback> pathfinders<napi_room_callback>;
template thread_local pathfinder_stack_type<isolated_vm_room_callback> pathfinders<isolated_vm_room_callback>;

template <class Lock, template <class> class LocalOf, template <class> class ValueOf, class Callback>
auto search(
	Lock lock,
	world_position_t origin,
	ValueOf<js::list_tag> goals,
	std::optional<js::forward<LocalOf<js::function_tag>>> room_callback,
	// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
	int plain_cost,
	int swamp_cost,
	int max_rooms,
	int max_ops,
	int max_cost,
	bool flee,
	double heuristic_weight
) -> std::optional<result> {
	auto [ heuristic, storage ] = heuristic_t::make_from_runtime(lock, goals, flee);
	return pathfinders<Callback>(util::overloaded{
		[]() -> std::optional<result> { throw js::runtime_error{u"too many concurrent pathfinder searches"}; },
		[ & ](auto& pf) -> std::optional<result> {
			// Run the search
			return pf.search(
				Callback{lock, *room_callback.value_or({})},
				origin,
				heuristic,
				{
					.heuristic_weight = heuristic_weight,
					.plain_cost = plain_cost,
					.swamp_cost = swamp_cost,
					.max_cost = max_cost,
					.max_ops = max_ops,
					.max_rooms = max_rooms,
				}
			);
		}
	});
}

// napi module
js::napi::napi_js_module module_namespace{
	std::type_identity<environment>{},
	[](auto& /*env*/) -> auto {
		constexpr auto search = ::search<const environment::lock&, napi::local_of, napi::value_of, napi_room_callback>;
		return std::tuple{
			std::in_place,
			std::pair{util::str<"loadTerrain">, js::free_function{load_terrain}},
			std::pair{util::str<"search">, js::free_function{search}},
			std::pair{util::str<"version">, 12},
		};
	}
};

// @isolated-vm/experimental addon
isolated_vm::addon sandbox_namespace{
	std::type_identity<std::monostate>{},
	[]() -> auto {
		constexpr auto search = ::search<const isolated_vm::runtime_lock&, isolated_vm::local_of, isolated_vm::value_of, isolated_vm_room_callback>;
		return std::tuple{
			std::in_place,
			std::pair{util::str<"search">, js::free_function{search}},
			std::pair{util::str<"version">, 12},
		};
	}
};
