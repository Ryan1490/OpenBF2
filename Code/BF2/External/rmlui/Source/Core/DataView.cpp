#include "DataView.h"
#include "../../Include/RmlUi/Core/Element.h"
#include <algorithm>

namespace Rml {

DataView::~DataView() {}

Element* DataView::GetElement() const
{
	Element* result = attached_element.get();
	if (!result)
		Log::Message(Log::LT_WARNING, "Could not retrieve element in view, was it destroyed?");
	return result;
}

int DataView::GetSortOrder() const
{
	return sort_order;
}

bool DataView::IsValid() const
{
	return static_cast<bool>(attached_element);
}

DataView::DataView(Element* element, int bias) : attached_element(element->GetObserverPtr()), sort_order(bias + 1000)
{
	RMLUI_ASSERT(bias >= -1000 && bias <= 999);

	if (element)
	{
		for (Element* parent = element->GetParentNode(); parent; parent = parent->GetParentNode())
			sort_order += 2000;
	}
}

DataViews::DataViews() {}

DataViews::~DataViews() {}

void DataViews::Add(DataViewPtr view)
{
	views_to_add.push_back(std::move(view));
}

void DataViews::OnElementRemove(Element* element)
{
	const auto own = views.equal_range(element);
	for (auto it = own.first; it != own.second; ++it)
		views_to_remove.push_back(std::move(it->second));
	views.erase(own.first, own.second);
}

bool DataViews::Update(DataModel& model, const DirtyVariables& dirty_variables, const DirtyElements& dirty_elements)
{
	bool result = false;
	size_t num_dirty_variables_prev = 0;

	// View updates may result in newly added views, or even new dirty variables. Thus, we do the
	// update recursively but with an upper limit. Without the loop, newly added views won't be
	// updated until the next Update() call.
	for (int i = 0; (i == 0 || !views_to_add.empty() || num_dirty_variables_prev != dirty_variables.size()) && i < 10; i++)
	{
		num_dirty_variables_prev = dirty_variables.size();

		Vector<DataView*> dirty_views;

		if (!views_to_add.empty())
		{
			for (auto&& view : views_to_add)
			{
				if (!view->IsValid()) // OpenBF2: its element is gone before the view was ever updated
					continue;

				dirty_views.push_back(view.get());
				for (const String& variable_name : view->GetVariableNameList())
					name_view_map.emplace(variable_name, NamedView{view.get(), view->GetArrayElement(variable_name)});

				Element* const element = view->GetElement();
				views.emplace(element, std::move(view));
			}
			views_to_add.clear();
		}

		for (const String& variable_name : dirty_variables)
		{
			auto pair = name_view_map.equal_range(variable_name);
			for (auto it = pair.first; it != pair.second; ++it)
				dirty_views.push_back(it->second.view);
		}

		// OpenBF2: where only some elements of an array have changed, the views of those and of the array as a whole.
		for (const auto& changed : dirty_elements)
		{
			if (i > 0 || dirty_variables.count(changed.first) != 0)
				continue;
			const Vector<int>& elements = changed.second;
			auto pair = name_view_map.equal_range(changed.first);
			for (auto it = pair.first; it != pair.second; ++it)
				if (it->second.element < 0 || std::find(elements.begin(), elements.end(), it->second.element) != elements.end())
					dirty_views.push_back(it->second.view);
		}

		// Remove duplicate entries
		std::sort(dirty_views.begin(), dirty_views.end());
		auto it_remove = std::unique(dirty_views.begin(), dirty_views.end());
		dirty_views.erase(it_remove, dirty_views.end());

		// Sort by the element's depth in the document tree so that any structural changes due to a changed variable are reflected in the element's
		// children. Eg. the 'data-for' view will remove children if any of its data variable array size is reduced.
		std::sort(dirty_views.begin(), dirty_views.end(), [](auto&& left, auto&& right) { return left->GetSortOrder() < right->GetSortOrder(); });

		for (DataView* view : dirty_views)
		{
			RMLUI_ASSERT(view);
			if (!view)
				continue;

			if (view->IsValid())
				result |= view->Update(model);
		}

		// Destroy views marked for destruction
		// OpenBF2: one walk through the names for all of them, not one for each: a page that closed took 0.2 s in a full match.
		if (!views_to_remove.empty())
		{
			Vector<const DataView*> gone;
			gone.reserve(views_to_remove.size());
			for (const auto& view : views_to_remove)
				gone.push_back(view.get());
			std::sort(gone.begin(), gone.end());

			for (auto it = name_view_map.begin(); it != name_view_map.end();)
			{
				if (std::binary_search(gone.begin(), gone.end(), it->second.view))
					it = name_view_map.erase(it);
				else
					++it;
			}

			views_to_remove.clear();
		}
	}

	return result;
}

} // namespace Rml
