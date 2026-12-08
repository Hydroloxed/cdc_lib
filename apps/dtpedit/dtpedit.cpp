#include "dtpedit.h"
#include "ui_dtpedit.h"
#include <QAbstractItemModel>
#include <QApplication>
#include <QCheckBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QTimer>
#include <Qt>
#include <bit>
#include <cdc_lib/resource/rsrc_reloc_input_stream.h>
#include <cdc_lib/resource/rsrc_relocation.h>
#include <cdc_lib/resource/tras/pc_w/tras_pc_w_relocation.h>
#include <cdc_lib/sdef/sdef_node.h>
#include <cdc_lib/sdef/sdef_parse.h>
#include <cdc_lib/sdef/sobj_node.h>
#include <cdc_lib/sdef/sobj_parse.h>
#include <exception>
#include <score/binary_io/binary_io.h>
#include <string>

class dtp_edit_tree_model : public QAbstractItemModel
{
public:
    enum column_index // NOLINT
    {
        ci_name,
        ci_value,
        ci_max,
    };

    explicit dtp_edit_tree_model(QWidget* a_parent) :
        QAbstractItemModel(a_parent),
        root_node{&dummy_data}
    {}

    void recreate(cdc_lib::sdef::sobj_node* a_root)
    {
        qt_to_sobj.clear();
        sobj_to_qt.clear();
        beginResetModel();
        root_node = a_root;
        endResetModel();
        // recreate_impl(a_root, QModelIndex{});
    }

    QVariant data(const QModelIndex& a_index, int a_role) const override
    {
        if(a_role == Qt::DisplayRole)
        {
            const auto* sobj = find_index(a_index);
            assert(sobj);
            if(root_node == &dummy_data)
                return "<Placeholder>";
            switch(a_index.column())
            {
                case ci_name:
                {
                    // TODO: Factor this out into a common SDEF function...
                    if(sobj->sdef->is_var())
                        return QString{sobj->sdef->as_var().name.c_str()};
                    if(sobj->sdef->is_struct())
                        return QString{sobj->sdef->as_struct().name.c_str()};
                    return "Error error error";
                }
                case ci_value:
                {
                    const auto& data = sobj->var_data;
                    if(data.is_bool())
                        return data.as_bool() ? "true" : "false";
                    if(data.is_int())
                        return QString::number(data.as_int());
                    if(data.is_uint())
                        return QString::number(data.as_uint());
                    if(data.is_float32())
                        return QString::number(data.as_float32());
                    if(data.is_float64())
                        return QString::number(data.as_float64());
                    if(data.is_string())
                        return QString::fromStdString(data.as_string());
                    return "Error error error";
                }
                default: return "Error error error";
            }
        }
        return {};
    }

    Qt::ItemFlags flags(const QModelIndex& a_index) const override
    {
        if(root_node == &dummy_data)
            return {};
        if(find_index(a_index))
            return Qt::ItemIsEnabled;
        return {};
    }

    QVariant headerData(int a_section, Qt::Orientation a_orientation, int a_role = Qt::DisplayRole) const override
    {
        if(a_role == Qt::DisplayRole && a_orientation == Qt::Horizontal)
        {
            switch(a_section)
            {
                case ci_name: return "Name";
                case ci_value: return "Value";
                default: return "Error error error";
            }
        }
        return {};
    }

    QModelIndex index(int a_row, int a_column, const QModelIndex& a_parent = {}) const override
    {
        printf("index %d,%d,%p row %d,col%d\n", a_parent.row(), a_parent.column(), a_parent.constInternalPointer(), a_row, a_column);
        if(a_parent.isValid() && (a_row < 0 || a_row >= rowCount(a_parent)
           || a_column < 0 || a_column >= columnCount(a_parent)))
           return {};
        
        if(!a_parent.isValid())
        {
            printf("    invalid parent\n");
            return createIndex(a_row, a_column, root_node);
        }

        const auto* node = find_index(a_parent);
        assert(node);
        printf("    child %d\n", a_row);
        const auto& child = node->children.at(a_row);

        return createIndex(a_row, a_column, child.get());
    }

    QModelIndex parent(const QModelIndex& a_index) const override
    {
        printf("parenting %d,%d,%p %s\n", a_index.row(), a_index.column(), a_index.constInternalPointer(), a_index.constInternalPointer() == root_node ? "(root)" : "");
        if(!a_index.isValid())
            return {};
    
        const auto* node = static_cast< const cdc_lib::sdef::sobj_node* >(a_index.constInternalPointer());
        assert(node);
        if(node->parent == root_node)
        {
            printf("    is root\n");
            return createIndex(0, 0, root_node);
        }
        const auto* parent = node->parent;
        if(!parent)
        {
            printf("    no sobj parent\n");
            return {};
        }
        int row = -1;
        for(int i = 0; i < parent->parent->children.size(); i++)
        {
            if(parent->parent->children.at(i).get() == parent)
            {
                row = i;
                break;
            }
        }
        assert(row != -1);
        printf("    parent found\n");
        return createIndex(row, 0, parent);
    }

    int rowCount(const QModelIndex& a_parent) const override
    {
        if(!a_parent.isValid())
            return 1;
        if(a_parent.column() > 0)
            return 0;
        const cdc_lib::sdef::sobj_node* node = find_index(a_parent);
        printf("rowCount %p %d\n", node, node ? node->children.size() : 1);
        return node ? node->children.size() : 1;
    }

    int columnCount([[maybe_unused]] const QModelIndex& a_parent) const override
    {
        return ci_max;
    }
private:
    [[nodiscard]] const cdc_lib::sdef::sobj_node* find_index(const QModelIndex& a_qt) const
    {
        // printf("Finding %d,%d,%p\n", a_qt.row(), a_qt.column(), a_qt.constInternalPointer());
        const cdc_lib::sdef::sobj_node* node = static_cast< const cdc_lib::sdef::sobj_node* >(a_qt.constInternalPointer());
        if(!node)
        {
            return root_node;
        }
        return node;
        // QModelIndex real_index = a_qt.siblingAtColumn(0);
        // if(qt_to_sobj.contains(real_index))
        // {
        //     return qt_to_sobj.at(real_index);
        // }
        // return nullptr;
    }

    std::map<QModelIndex, cdc_lib::sdef::sobj_node*> qt_to_sobj;
    std::map<cdc_lib::sdef::sobj_node*, QModelIndex> sobj_to_qt;
    cdc_lib::sdef::sobj_node* root_node;
    cdc_lib::sdef::sobj_node dummy_data{};
};

dtp_edit::dtp_edit(QWidget* a_parent) :
    QMainWindow(a_parent),
    ui{new Ui_MainWindow},
    sobj_tree_model(new dtp_edit_tree_model{this})
{
    ui->setupUi(this);
    ui->openButton->setDefaultAction(ui->actionOpen);
    ui->compileButton->setDefaultAction(ui->actionCompile);
    ui->hasRelocTableCheckBox->setChecked(has_reloc_table);
    connect(ui->hasRelocTableCheckBox, &QCheckBox::clicked, this, [this](bool a_checked)
    {
        has_reloc_table = a_checked;
    } );

    connect(ui->actionCompile, &QAction::triggered, this, [this](bool)
    {
        compile();
    });

    connect(ui->actionOpen, &QAction::triggered, this, [this](bool)
    {
        open();
    });

    ui->outputTreeView->setModel(sobj_tree_model);
}

void dtp_edit::compile()
{
    if(file_name.empty())
    {
        QMessageBox::critical(this, "Compilation failed", "Open a file before you compile");
        return;
    }
    std::string input_sdef = ui->inputTextEdit->toPlainText().toStdString();
    try
    {
        compiled_sdef.reset();
        compiled_sdef = cdc_lib::sdef::parse_sdef(input_sdef);
    }
    catch(std::exception& e)
    {
        QString error_message = "SDEF compilation failed: \n";
        error_message += e.what();
        QMessageBox::critical(this, "SDEF error", error_message);
        return;
    }

    std::string root_struct_name = ui->rootStructLineEdit->text().toStdString();
    cdc_lib::sdef::sdef_node* root_struct = compiled_sdef->find_type(root_struct_name);

    try
    {
        compiled_sobj.reset();
        // TODO: Hardcoded big endian!
        auto input_interface = score::binary_io::open_file(file_name, std::endian::big);
        std::vector<cdc_lib::resource::cooked_relocation> relocations;
        if(has_reloc_table)
        {
            relocations = cdc_lib::resource::tras::pc_w::load_relocation_table(*input_interface);
        }
        cdc_lib::resource::reloc_istream ristream{*input_interface, relocations, 4};
        compiled_sobj = cdc_lib::sdef::parse_sobj(root_struct, ristream);
        sobj_tree_model->recreate(compiled_sobj.get());
    }
    catch(std::exception& e)
    {
        QString error_message = "SOBJ compilation failed: \n";
        error_message += e.what();
        QMessageBox::critical(this, "SOBJ error", error_message);
        return;
    }
}

void dtp_edit::open()
{
    QString opened_file_name = QFileDialog::getOpenFileName(this, "Open file");
    file_name = opened_file_name.toStdString();
    ui->outputTreeView->setHeaderHidden(false);
    ui->outputTreeView->header()->setVisible(true);
}

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    dtp_edit main_window{};
    main_window.show();
    return app.exec(); // NOLINT
}
