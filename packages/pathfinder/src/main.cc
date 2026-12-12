// macos:
// CC=/opt/homebrew/Cellar/llvm/22.1.0/bin/clang CXX=/opt/homebrew/Cellar/llvm/22.1.0/bin/clang++ cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_MODULE_PATH="$(pnpm exec auto_js cmake-include)" -DCMAKE_CXX_STDLIB_MODULES_JSON=/opt/homebrew/opt/llvm/lib/c++/libc++.modules.json -G Ninja -B build && ninja -C build
// linux:
// CC=clang-22 CXX=clang++-22 cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_MODULE_PATH="$(pnpm exec auto_js cmake-include)" -G Ninja -B build && ninja -C build

// NODE_OPTIONS='--no-node-snapshot --experimental-vm-modules --enable-source-maps' lldb-22 node packages/xxscreeps/bin/xxscreeps.js test
#include <auto_js/export_tag.h>
#include <napi_js_initialize.h>
import auto_js;
import isolated_vm;
import napi_js;
import screeps;
import std;
import util;
import v8_js;
import v8;
using namespace screeps;
using namespace std::string_view_literals;
namespace iv8 = js::iv8;
namespace napi = js::napi;

constexpr auto k_max_rooms = 64;

// String table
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

// Check termination signal (legacy isolated-vm only for now)
auto check_termination(iv8::context_lock_witness lock) -> void {
	if (lock.isolate()->IsExecutionTerminating()) {
		throw iv8::pending_error{};
	}
}

auto check_termination(const auto& /*lock*/) -> void {}

// napi environment (holds string table)
class environment
		: public napi::environment,
			public napi::string_table<string_literals> {
	public:
		using lock = js::napi::environment_lock_witness_of<environment>;
		using js::napi::environment::environment;
};

// Invoke the user `roomCallback` and adapt for the pathfinder
template <class Lock, class Local>
class room_callback {
	public:
		room_callback() = default;
		explicit room_callback(const Lock& lock, std::optional<js::forward<Local>> maybe_room_callback) :
				lock_{&lock},
				maybe_room_callback_{maybe_room_callback} {}

		auto operator()(room_location_t room) -> room_callback_result_type {
			if (maybe_room_callback_) {
				return (**maybe_room_callback_)->template call<room_callback_result_type>(*lock_, room);
			} else {
				return js::undefined{};
			}
		}

		auto check_termination() const -> void { ::check_termination(*lock_); }

	private:
		const Lock* lock_{};
		std::optional<js::forward<Local>> maybe_room_callback_;
};

// Each thread gets two pathfinders per host. The first can search 64 rooms and is 2.03mb, and the
// second can only search one room but is 159kb. A recursive call will give you the smaller
// pathfinder, and then any after that will throw.
template <class Callback>
thread_local resource_recursion_stack<pathfinder<Callback, k_max_rooms>, pathfinder<Callback, 1>> pathfinders;

template <class Lock, class Local, template <class> class ValueOf>
auto search(
	Lock lock,
	world_position_t origin,
	ValueOf<js::list_tag> goals,
	std::optional<js::forward<Local>> maybe_room_callback,
	// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
	int plain_cost,
	int swamp_cost,
	int max_rooms,
	int max_ops,
	int max_cost,
	bool flee,
	double heuristic_weight
) -> std::optional<result> {
	using callback_type = room_callback<std::remove_cvref_t<Lock>, Local>;
	auto [ heuristic, storage ] = heuristic_t::make_from_runtime(lock, goals, flee);
	return pathfinders<callback_type>(util::overloaded{
		[]() -> std::optional<result> { throw js::runtime_error{u"too many concurrent pathfinder searches"}; },
		[ & ](auto& pf) -> std::optional<result> {
			// Run the search
			return pf.search(
				callback_type{lock, maybe_room_callback},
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

// nodejs module
js::napi::napi_js_module module_namespace{
	std::in_place_type<environment>,
	[](const auto& /*lock*/) -> auto {
		constexpr auto search = ::search<const environment::lock&, napi::local_of<js::function_tag>, napi::value_of>;
		return std::tuple{
			std::in_place,
			std::pair{util::str<"loadTerrain">, js::free_function{load_terrain}},
			std::pair{util::str<"search">, js::free_function{search}},
			std::pair{util::str<"version">, 12},
		};
	}
};

// `@isolated-vm/experimental` addon
isolated_vm::addon sandbox_namespace{
	std::in_place_type<std::monostate>,
	[]() -> auto {
		constexpr auto search = std::cw<::search<const isolated_vm::runtime_lock&, isolated_vm::local_of<js::function_tag>, isolated_vm::value_of>>;
		return std::tuple{
			std::in_place,
			std::pair{util::str<"search">, js::free_function{search}},
			std::pair{util::str<"version">, 12},
		};
	}
};

// Legacy `isolated-vm` module
extern "C" ADDON_EXPORT auto InitForContext(v8::Isolate* isolate, v8::Local<v8::Context> context, v8::Local<v8::Object> target) -> void {
	auto isolate_witness = iv8::isolate_lock_witness::make_witness(isolate);
	auto context_witness = iv8::context_lock_witness::make_witness(isolate_witness, context);
	constexpr auto search = ::search<iv8::context_lock_witness, v8::Local<iv8::Function>, iv8::value_of>;
	iv8::object_assign(
		context_witness,
		target,
		std::tuple{
			std::pair{util::str<"loadTerrain">, js::free_function{load_terrain}},
			std::pair{util::str<"search">, js::free_function{search}},
			std::pair{util::str<"version">, 12},
		}
	);
}
