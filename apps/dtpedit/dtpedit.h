#ifndef DTPEDIT_H
#define DTPEDIT_H
#include "cdc_lib/sdef/sobj_node.h"
#include "ui_dtpedit.h"
#include <QMainWindow>
#include <cdc_lib/sdef/sdef_node.h>
#include <optional>
#include <string>

class dtp_edit_tree_model;

class dtp_edit : public QMainWindow
{
    Q_OBJECT
public:
    explicit dtp_edit(QWidget* a_parent = nullptr);
    dtp_edit(const dtp_edit &) = delete;
    dtp_edit(dtp_edit &&) = delete;
    dtp_edit &operator=(const dtp_edit &) = delete;
    dtp_edit &operator=(dtp_edit &&) = delete;
    virtual ~dtp_edit() = default;

  private:
    void compile();
    void open();

    Ui_MainWindow* ui{};
    bool has_reloc_table{true};
    std::string file_name{};
    std::optional< cdc_lib::sdef::sdef_node > compiled_sdef;
    std::unique_ptr< cdc_lib::sdef::sobj_node > compiled_sobj;
    dtp_edit_tree_model* sobj_tree_model;
};

#endif
