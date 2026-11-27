// The list cursor searches by id, retaining count as the no-match index.
#include "civ3/ui/list_box.h"

namespace civ3::ui {

namespace {
int32_t seek_id(ListBoxBase self, int32_t id) {
	const NameList rows = self.rows();
	if (rows.first()) {
		rows.rewind();
		for (int32_t i = 0; i < rows.count(); ++i) {
			if (rows.at_cursor().id() == id) break;
			rows.index() += 1;
			rows.cursor() = rows.at_cursor().next().get();
		}
	}
	return rows.index();
}
}

void list_part_select_id(ListBoxBase self, int32_t id) {
	self.selected() = seek_id(self, id);
}

int32_t list_part_find_id(ListBoxBase self, int32_t id) {
	return seek_id(self, id);
}

} // namespace civ3::ui

