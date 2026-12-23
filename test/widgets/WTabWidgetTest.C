/*
 * Copyright (C) 2026 Emweb bv, Herent, Belgium.
 *
 * See the LICENSE file for terms of use.
 */
#include <boost/test/unit_test.hpp>

#include <Wt/Core/observing_ptr.hpp>

#include <Wt/Test/WTestEnvironment.h>

#include <Wt/WApplication.h>
#include <Wt/WMenu.h>
#include <Wt/WMenuItem.h>
#include <Wt/WStackedWidget.h>
#include <Wt/WTabWidget.h>
#include <Wt/WText.h>

#include "web/DomElement.h"

BOOST_AUTO_TEST_CASE(WTabWidget_removeTab_transfers_content_ownership)
{
  Wt::Test::WTestEnvironment environment;
  Wt::WApplication app(environment);

  auto checkRemoval = [](Wt::ContentLoading policy, bool selectTab) {
    auto tabs = std::make_unique<Wt::WTabWidget>();
    tabs->addTab(std::make_unique<Wt::WText>("First tab"), "First tab");
    tabs->load();

    auto content = std::make_unique<Wt::WText>("Tab content");
    auto *widget = content.get();
    Wt::observing_ptr<Wt::WWidget> observer = widget;

    tabs->addTab(std::move(content), "Removable tab", policy);

    if (selectTab) {
      tabs->setCurrentWidget(widget);
    }

    // Test possible states
    bool hasParent = widget->parent() != nullptr;
    bool isInDOM = selectTab || policy == Wt::ContentLoading::Eager;
    BOOST_TEST(hasParent == isInDOM);

    // Do removal
    auto removed = tabs->removeTab(widget);
    BOOST_TEST(removed.get() == widget);
    BOOST_TEST(observer.get() == widget);

    if (removed) {
      BOOST_TEST(removed->parent() == nullptr);
    }

    // Remove the actual widget
    removed.reset();
    BOOST_TEST(observer.get() == nullptr);
  };

  checkRemoval(Wt::ContentLoading::Eager, false);
  checkRemoval(Wt::ContentLoading::Eager, true);
  checkRemoval(Wt::ContentLoading::Lazy, false);
  checkRemoval(Wt::ContentLoading::Lazy, true);
}

BOOST_AUTO_TEST_CASE(WTabWidget_menu_content_verification)
{
  Wt::Test::WTestEnvironment environment;
  Wt::WApplication app(environment);

  auto checkRemoval = [](Wt::ContentLoading policy, bool selectTab) {
    auto tabs = std::make_unique<Wt::WTabWidget>();
    tabs->addTab(std::make_unique<Wt::WText>("First tab"), "First tab");
    tabs->load();

    auto content = std::make_unique<Wt::WText>("Tab content");
    auto *widget = content.get();
    Wt::observing_ptr<Wt::WWidget> observer = widget;

    auto menuItem = tabs->addTab(std::move(content), "Removable tab", policy);

    if (selectTab) {
      tabs->setCurrentWidget(widget);
    }

    // Item + main WTab
    BOOST_TEST(tabs->count() == 2);
    BOOST_TEST(tabs->contentsStack()->count() == 2);
    BOOST_TEST(menuItem->parentMenu()->count() == 2);
    BOOST_TEST(menuItem->parentMenu()->contentsStack()->count() == 2);

    // Do removal
    auto removed = tabs->removeTab(widget);

    BOOST_TEST(tabs->count() == 1);
    BOOST_TEST(tabs->contentsStack()->count() == 1);
  };

  checkRemoval(Wt::ContentLoading::Eager, false);
  checkRemoval(Wt::ContentLoading::Eager, true);
  checkRemoval(Wt::ContentLoading::Lazy, false);
  checkRemoval(Wt::ContentLoading::Lazy, true);
}
